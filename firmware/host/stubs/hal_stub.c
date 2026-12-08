/* hal_stub.c — host HAL stubs + fake DW12 I2C slave. See hal_stub.h.
 *
 * Bus model: the slave watches SCL/SDA line levels after every GPIO
 * call. SCL rising = clock a bit (sample SDA when receiving, count
 * when sending); SCL falling = advance the transmit bit / consume the
 * ACK; SDA falling while SCL high = START; SDA rising while SCL high
 * = STOP. The slave drives SDA only (never SCL — no clock stretching).
 */
#include "hal_stub.h"
#include "flash.h"  /* FLASH_BASE_ADDR (stub SDK header) */
#include <string.h>

/* ------------------------------------------------------------ GPIO mock
 * Register-based, mirroring the SDK (gpio.c): direction lives in
 * AP_GPIO->swporta_ddr, output level in swporta_dr, input level in
 * ext_porta. The pin_assignments context is modelled too: asking for
 * INPUT on a pin already assigned OUTPUT returns -1 (the SDK's
 * PPlus_ERR_INVALID_STATE, gpio.c:238) WITHOUT changing DDR — this
 * is what made the old i2c_bb.c release() silently fail on hardware
 * (review a9). ext_porta is refreshed from the line levels on every
 * bus_update(). */
#define STUB_NPINS 23
static AP_GPIO_TypeDef s_ap_gpio;
AP_GPIO_TypeDef *AP_GPIO = &s_ap_gpio;
static uint8_t s_assign[STUB_NPINS];   /* 0 = in/unassigned, 1 = out */
static uint8_t s_pull[STUB_NPINS];     /* last hal_gpio_pull_set() */
static uint8_t s_retained[STUB_NPINS]; /* hal_gpioretention_register() */
static int s_pin_init_count = 0;
static uint32_t s_now_ms = 0;
static uint32_t s_delay_us = 0;
static bool s_force_sda_low = false;

/* Line levels, from the registers (NOT from ext_porta — ext_porta is
 * an output of this model). SCL: the slave never pulls it; released
 * = pulled high by R2. SDA: released = slave-driven or pulled high. */
static int scl_line(void);
static int sda_line(void);

/* ------------------------------------------------------- DW12 slave state */
enum { SL_IDLE, SL_ADDR, SL_REG, SL_WRITE_DATA, SL_SEND_DATA };
static uint8_t s_regs[256];
static uint8_t s_fifo[192];   /* FIFO sample bytes (burst reads only) */
static uint8_t s_fifo_n = 0;  /* samples loaded (0 = FIFO empty) */
static uint8_t s_burst_base = 0xFF;  /* reg the current burst started at */
static uint8_t s_state = SL_IDLE;
static uint8_t s_bitcnt = 0;   /* bits clocked in the current byte */
static uint8_t s_shift = 0;    /* byte being received */
static uint8_t s_reg_ptr = 0;
static uint8_t s_reading = 0;  /* address byte said READ */
static uint8_t s_slave_sda_low = 0;  /* slave pulling SDA low */
static uint8_t s_ack_pending = 0;    /* ACK driven, 9th clock not seen yet */
static uint8_t s_ack_seen = 0;       /* 9th (ACK) clock rise seen */
/* Fault injection (fix round v4.5-fw-1, A6 / N5): NACK the READ
 * address byte of the NEXT burst read once, then clear. Models a
 * mid-burst I2C abort: the write phase (addr+W, register) succeeds
 * and the read phase (repeated START, addr+R) is NACKed, so the
 * burst returns -2 before any sample is clocked out. The app's
 * collar_fifo_drain() retries once; the retry must succeed and the
 * window must still complete. s_read_addr_nack_count records how
 * many times the fault fired, so the test can prove it fired. */
static uint8_t s_fail_next_read_addr = 0;
static uint32_t s_read_addr_nack_count = 0;
static uint8_t s_write_log_reg[256];
static uint8_t s_write_log_val[256];
static int s_write_log_n = 0;

static int scl_line(void)
{
    /* SCL pin is GPIO_P11 (enum 7). Slave never pulls SCL. */
    if (AP_GPIO->swporta_ddr & BIT(GPIO_P11))
        return (AP_GPIO->swporta_dr & BIT(GPIO_P11)) ? 1 : 0;
    return 1;  /* released: R2 pulls high */
}

static int sda_line(void)
{
    if (s_force_sda_low) return 0;
    if (AP_GPIO->swporta_ddr & BIT(GPIO_P14))
        return (AP_GPIO->swporta_dr & BIT(GPIO_P14)) ? 1 : 0;
    return s_slave_sda_low ? 0 : 1;
}

/* Refresh ext_porta from the line levels (what hal_gpio_read sees
 * for input pins). Non-bus pins read high when released. */
static void refresh_ext_porta(void)
{
    uint32_t ext = 0xFFFFFFFFu;
    if (scl_line() == 0) ext &= ~BIT(GPIO_P11);
    if (sda_line() == 0) ext &= ~BIT(GPIO_P14);
    for (int p = 0; p < STUB_NPINS; p++) {
        if (p == GPIO_P11 || p == GPIO_P14) continue;
        if ((AP_GPIO->swporta_ddr & BIT(p))
            && !(AP_GPIO->swporta_dr & BIT(p)))
            ext &= ~BIT(p);
    }
    AP_GPIO->ext_porta = ext;
}

static uint8_t send_bit(void)
{
    /* Bit (7 - s_bitcnt) of the current byte. A burst started at
     * 0x28 serves the FIFO buffer (the real chip's FIFO read does
     * not walk into the FIFO_CTRL/SAMPLES registers at 0x2E/0x2F);
     * any other read serves the flat register map. */
    uint8_t byte;
    if (s_burst_base == 0x28 && s_fifo_n > 0
        && s_reg_ptr >= 0x28
        && (unsigned)(s_reg_ptr - 0x28) < sizeof(s_fifo))
        byte = s_fifo[s_reg_ptr - 0x28];
    else
        byte = s_regs[s_reg_ptr];
    return (uint8_t)((byte >> (7 - s_bitcnt)) & 1u);
}

static void slave_drive_send_bit(void)
{
    s_slave_sda_low = (send_bit() == 0) ? 1 : 0;
}

/* Called when a full byte has been received (bitcnt reached 8). Sets
 * the ACK/NACK the slave will drive on the 9th clock. */
static void byte_received(uint8_t b)
{
    switch (s_state) {
    case SL_ADDR:
        if ((uint8_t)(b >> 1) == 0x18) {
            /* Fault injection (A6/N5): NACK the READ address byte
             * of the next burst read once. A WRITE address is never
             * failed (the register phase must succeed for the
             * scenario to be a read-phase abort). */
            if (s_fail_next_read_addr && (b & 1u)) {
                s_fail_next_read_addr = 0;
                s_read_addr_nack_count++;
                s_reading = 0;
                s_slave_sda_low = 0;  /* NACK */
                s_ack_pending = 1;
                break;
            }
            s_reading = (uint8_t)(b & 1u);
            s_slave_sda_low = 1;  /* ACK */
            s_ack_pending = 1;
        } else {
            s_reading = 0;
            s_slave_sda_low = 0;  /* NACK: leave SDA released (high) */
            s_ack_pending = 1;    /* still a 9th clock to consume */
        }
        break;
    case SL_REG:
        s_reg_ptr = b;
        s_burst_base = b;
        s_slave_sda_low = 1;  /* ACK */
        s_ack_pending = 1;
        break;
    case SL_WRITE_DATA:
        if (s_write_log_n < 256) {
            s_write_log_reg[s_write_log_n] = s_reg_ptr;
            s_write_log_val[s_write_log_n] = b;
            s_write_log_n++;
        }
        /* Soft-reset auto-clear: writing 0x40 to CTRL2 resets the
         * part, which restores CTRL2 to its default 0x04 (IF_ADD_INC).
         * The driver polls CTRL2 until bit 6 clears — it must see it
         * clear, or dw12_init() fails with -5. */
        if (s_reg_ptr == 0x21 && b == 0x40) s_regs[s_reg_ptr] = 0x04;
        else s_regs[s_reg_ptr] = b;
        s_reg_ptr++;
        s_slave_sda_low = 1;  /* ACK */
        s_ack_pending = 1;
        break;
    default:
        s_slave_sda_low = 0;
        break;
    }
}

/* SCL rising edge. */
static void on_scl_rise(void)
{
    if (s_state == SL_IDLE) return;
    if (s_bitcnt == 8) {
        /* 9th clock (ACK bit). */
        if (s_state == SL_SEND_DATA) {
            if (sda_line() == 0) {
                /* Master ACKed: next byte. */
                s_reg_ptr++;
                s_bitcnt = 0;
                slave_drive_send_bit();
            } else {
                /* Master NACKed: end of read. */
                s_state = SL_IDLE;
                s_bitcnt = 0;
                s_slave_sda_low = 0;
            }
        } else if (s_ack_pending) {
            /* Receive states: the master is sampling our ACK/NACK
             * now; the ACK stays driven until the fall after this
             * clock (see on_scl_fall). */
            s_ack_seen = 1;
        }
        return;
    }
    if (s_state == SL_SEND_DATA) {
        s_bitcnt++;  /* master sampled the bit we presented */
    } else {
        s_shift = (uint8_t)((s_shift << 1) | (sda_line() & 1));
        s_bitcnt++;
        if (s_bitcnt == 8) byte_received(s_shift);
    }
}

/* SCL falling edge. */
static void on_scl_fall(void)
{
    if (s_state == SL_IDLE) return;
    if (s_ack_seen) {
        /* Fall after the 9th (ACK) clock: consume the ACK, release
         * SDA, move to the next state. NOTE: s_bitcnt/s_shift are
         * cleared BEFORE presenting the first transmit bit — send_bit()
         * indexes (7 - s_bitcnt), so driving a bit while s_bitcnt is
         * still 8 would shift by -1 (undefined behaviour). The address
         * byte is saved first because the transition reads it. */
        uint8_t addr_byte = s_shift;
        s_slave_sda_low = 0;
        s_ack_pending = 0;
        s_ack_seen = 0;
        s_bitcnt = 0;
        s_shift = 0;
        if (s_state == SL_ADDR) {
            if ((uint8_t)(addr_byte >> 1) != 0x18) {
                s_state = SL_IDLE;  /* NACKed address: no such slave */
            } else if (s_reading) {
                s_state = SL_SEND_DATA;
                slave_drive_send_bit();
            } else {
                s_state = SL_REG;
            }
        } else if (s_state == SL_REG) {
            s_state = SL_WRITE_DATA;
        }
        /* SL_WRITE_DATA stays; SL_SEND_DATA's ACK is handled on rise. */
        return;
    }
    if (s_ack_pending) {
        /* Fall at the end of the 8th bit: the ACK clock has not
         * happened yet — the ACK stays driven. (The old code consumed
         * the ACK here, so the master read NACK on the 9th clock.) */
        return;
    }
    if (s_state == SL_SEND_DATA && s_bitcnt == 8) {
        /* The master just sampled our 8th bit. Release SDA NOW (on
         * this fall, while SCL is low) so the master can drive the
         * ACK/NACK bit on the 9th clock. Holding bit0 through the
         * 9th clock wedges the bus: a NACK reads as ACK, the STOP is
         * never seen, and every later byte "ACKs" while nothing is
         * logged. */
        s_slave_sda_low = 0;
        return;
    }
    if (s_state == SL_SEND_DATA && s_bitcnt < 8) {
        /* Present the next bit while SCL is low. */
        slave_drive_send_bit();
    }
}

static int s_prev_scl = 1, s_prev_sda = 1;

static void bus_update(void)
{
    refresh_ext_porta();
    int scl = scl_line(), sda = sda_line();
    if (scl != s_prev_scl) {
        if (scl == 1) on_scl_rise();
        else on_scl_fall();
        s_prev_scl = scl;
        /* The slave may have changed SDA while handling this clock
         * edge (ACK drive, next transmit bit). That is clocking, not
         * a START/STOP — adopt the new SDA level silently. START/STOP
         * are only evaluated below, when SDA moves with SCL stable. */
        s_prev_sda = sda_line();
        refresh_ext_porta();
        return;
    }
    if (sda != s_prev_sda) {
        if (scl == 1) {
            if (sda == 0) {
                /* START (incl. repeated START): fresh transaction.
                 * NOTE: s_burst_base is NOT cleared here — a repeated
                 * START sits between the register phase (which set
                 * it) and the data phase (which needs it). */
                s_state = SL_ADDR;
                s_bitcnt = 0;
                s_shift = 0;
                s_slave_sda_low = 0;
                s_ack_pending = 0;
                s_ack_seen = 0;
            } else {
                /* STOP. */
                s_burst_base = 0xFF;
                s_state = SL_IDLE;
                s_bitcnt = 0;
                s_slave_sda_low = 0;
                s_ack_pending = 0;
                s_ack_seen = 0;
            }
        }
        s_prev_sda = sda;
    }
}

/* ------------------------------------------------------------ HAL stubs */
void hal_delay_us(uint32_t us)
{
    s_delay_us += us;
    /* The fast path (hal_gpio_fast.c) writes AP_GPIO->swporta_ddr/dr
     * directly, with no stub call per edge — so the slave would never
     * see a transition. The bit-bang driver calls hal_delay_us()
     * after EVERY half-bit, so bus_update() here is the heartbeat
     * that lets the slave observe the bus. (On the target this
     * function is WaitUs(); the slave is real hardware.) */
    bus_update();
}

uint32_t hal_now_ms(void) { return s_now_ms; }

void hal_gpio_write(gpio_pin_e pin, uint8_t en)
{
    /* SDK gpio.c:161-173: set DR, then pin_init(OUTPUT). */
    if (pin < STUB_NPINS) {
        if (en) AP_GPIO->swporta_dr |= BIT(pin);
        else AP_GPIO->swporta_dr &= ~BIT(pin);
        (void)hal_gpio_pin_init(pin, GPIO_OUTPUT);
        bus_update();
    }
}

void hal_gpio_fast_write(gpio_pin_e pin, uint8_t en)
{
    /* SDK gpio.c:175-184: DR only, no pin_init. */
    if (pin < STUB_NPINS) {
        if (en) AP_GPIO->swporta_dr |= BIT(pin);
        else AP_GPIO->swporta_dr &= ~BIT(pin);
        bus_update();
    }
}

bool hal_gpio_read(gpio_pin_e pin)
{
    /* SDK gpio.c:186-196: DDR set -> DR, else ext_porta. ext_porta
     * is hardware on the target; here it is refreshed only in
     * bus_update(), while the fast path writes DDR/DR directly
     * without a bus_update() — so compute the live line level
     * instead of trusting the cached ext_porta. (The bus pins read
     * through scl_line()/sda_line(), which see the registers and
     * the slave state directly.) */
    if (pin >= STUB_NPINS) return false;
    if (pin == GPIO_P11) return scl_line() ? true : false;
    if (pin == GPIO_P14) return sda_line() ? true : false;
    if (AP_GPIO->swporta_ddr & BIT(pin))
        return (AP_GPIO->swporta_dr & BIT(pin)) ? true : false;
    return true;  /* released input reads high */
}

int hal_gpio_pin_init(gpio_pin_e pin, gpio_dir_t type)
{
    /* SDK gpio.c:233-261: INPUT on a pin assigned OUTPUT is refused
     * (PPlus_ERR_INVALID_STATE) and DDR is left alone. */
    if (pin >= STUB_NPINS) return -1;
    s_pin_init_count++;
    if (type == GPIO_INPUT && s_assign[pin] == 1) return -1;
    if (type == GPIO_OUTPUT) {
        AP_GPIO->swporta_ddr |= BIT(pin);
        s_assign[pin] = 1;
    } else {
        AP_GPIO->swporta_ddr &= ~BIT(pin);
        s_assign[pin] = 0;
    }
    bus_update();
    return 0;
}

void hal_gpio_pull_set(gpio_pin_e pin, gpio_pupd_e type)
{
    if (pin < STUB_NPINS) s_pull[pin] = (uint8_t)type;
}

int hal_gpio_cfg_analog_io(gpio_pin_e pin, bit_action_e value)
{
    (void)pin; (void)value;
    return 0;
}

void hal_gpio_wakeup_set(gpio_pin_e pin, gpio_polarity_e type)
{
    (void)pin; (void)type;
}

int hal_gpioin_register(gpio_pin_e pin, gpioin_Hdl_t posedgeHdl,
                        gpioin_Hdl_t negedgeHdl)
{
    (void)pin; (void)posedgeHdl; (void)negedgeHdl;
    return 0;
}

int hal_gpioretention_register(gpio_pin_e pin)
{
    if (pin < STUB_NPINS) s_retained[pin] = 1;
    return 0;
}
int hal_gpioretention_unregister(gpio_pin_e pin)
{
    if (pin < STUB_NPINS) s_retained[pin] = 0;
    return 0;
}

/* RAM-backed SNV: one 64-byte slot per ID. */
static uint8_t s_snv[256][64];
static uint8_t s_snv_len[256];
static uint8_t s_snv_valid[256];

int hal_snv_read(uint8_t id, uint8_t len, void *buf)
{
    if (buf == NULL || !s_snv_valid[id] || len > s_snv_len[id]) return -1;
    memcpy(buf, s_snv[id], len);
    return 0;
}

int hal_snv_write(uint8_t id, uint8_t len, const void *buf)
{
    if (buf == NULL || len > 64) return -1;
    memcpy(s_snv[id], buf, len);
    s_snv_len[id] = len;
    s_snv_valid[id] = 1;
    return 0;
}

/* RAM-backed raw flash: 4 KB window at the SDK base address. */
static uint8_t s_flash[4096];

/* Flash-FS free space (fix round v4.4-fw-3, audit #2): the stub
 * models hal_fs_get_free_size() with a scripted value so tests can
 * drive the pre-write gate both ways. Default: 4096 bytes (plenty).
 * Set with stub_fs_set_free_size(). */
static uint32_t s_fs_free_size = 4096;

int hal_fs_get_free_size(uint32_t *free_size)
{
    if (free_size == NULL) return -1;
    *free_size = s_fs_free_size;
    return 0;
}

int hal_fs_garbage_collect(void) { return 0; }

void stub_fs_set_free_size(uint32_t free_size)
{
    s_fs_free_size = free_size;
}

int hal_flash_read(uint32_t addr, uint8_t *buf, uint32_t len)
{
    uint32_t off;
    if (buf == NULL || addr < FLASH_BASE_ADDR) return -1;
    off = addr - FLASH_BASE_ADDR;
    if (off + len > sizeof(s_flash)) return -1;
    memcpy(buf, &s_flash[off], len);
    return 0;
}

int hal_flash_write(uint32_t addr, uint8_t *buf, uint32_t len)
{
    uint32_t off;
    if (buf == NULL || addr < FLASH_BASE_ADDR) return -1;
    off = addr - FLASH_BASE_ADDR;
    if (off + len > sizeof(s_flash)) return -1;
    memcpy(&s_flash[off], buf, len);
    return 0;
}

int hal_flash_erase_sector(uint32_t addr)
{
    uint32_t off;
    if (addr < FLASH_BASE_ADDR) return -1;
    off = addr - FLASH_BASE_ADDR;
    if (off + 4096 > sizeof(s_flash)) return -1;
    memset(&s_flash[off], 0xFF, 4096);
    return 0;
}

/* ------------------------------------------------------------ test control */
void stub_reset(void)
{
    memset(&s_ap_gpio, 0, sizeof(s_ap_gpio));
    memset(s_assign, 0, sizeof(s_assign));
    memset(s_pull, 0, sizeof(s_pull));
    memset(s_retained, 0, sizeof(s_retained));
    s_pin_init_count = 0;
    s_ap_gpio.ext_porta = 0xFFFFFFFFu;  /* all inputs read high */
    memset(s_regs, 0, sizeof(s_regs));
    memset(s_fifo, 0, sizeof(s_fifo));
    s_fifo_n = 0;
    s_burst_base = 0xFF;
    memset(s_snv_valid, 0, sizeof(s_snv_valid));
    memset(s_flash, 0xFF, sizeof(s_flash));
    s_fs_free_size = 4096;  /* plenty of free FS space by default */
    s_regs[0x0F] = 0x44;  /* WHO_AM_I */
    s_regs[0x21] = 0x04;  /* CTRL2 default: IF_ADD_INC */
    s_state = SL_IDLE;
    s_bitcnt = 0;
    s_shift = 0;
    s_reg_ptr = 0;
    s_fail_next_read_addr = 0;
    s_read_addr_nack_count = 0;
    s_reading = 0;
    s_slave_sda_low = 0;
    s_ack_pending = 0;
    s_ack_seen = 0;
    s_write_log_n = 0;
    s_now_ms = 0;
    s_delay_us = 0;
    s_force_sda_low = false;
    s_prev_scl = 1;
    s_prev_sda = 1;
}

uint32_t stub_millis(void) { return s_now_ms; }
void stub_advance_ms(uint32_t ms) { s_now_ms += ms; }
uint32_t stub_delay_us_total(void) { return s_delay_us; }

void stub_dw12_set_reg(uint8_t reg, uint8_t val) { s_regs[reg] = val; }
uint8_t stub_dw12_get_reg(uint8_t reg) { return s_regs[reg]; }

int stub_dw12_write_count(void) { return s_write_log_n; }

void stub_dw12_write_at(int i, uint8_t *reg, uint8_t *val)
{
    if (i >= 0 && i < s_write_log_n) {
        *reg = s_write_log_reg[i];
        *val = s_write_log_val[i];
    }
}

void stub_force_sda_low(bool force)
{
    s_force_sda_low = force;
    bus_update();
}

/* Fault injection (fix round v4.5-fw-1, A6 / N5): arm a one-shot
 * NACK of the READ address byte of the next burst read. */
void stub_dw12_fail_next_read_addr(void)
{
    s_fail_next_read_addr = 1;
}

/* How many times the read-address NACK fault has fired. */
uint32_t stub_dw12_read_addr_nack_count(void)
{
    return s_read_addr_nack_count;
}

/* ---- fix-round test accessors (review a9, B1, B2) ---- */
int stub_pin_init_count(void) { return s_pin_init_count; }

int stub_pin_pull(gpio_pin_e pin)
{
    return (pin < STUB_NPINS) ? (int)s_pull[pin] : -1;
}

int stub_pin_retained(gpio_pin_e pin)
{
    return (pin < STUB_NPINS) ? (int)s_retained[pin] : 0;
}

int stub_gpio_dr_bit(gpio_pin_e pin)
{
    return (pin < STUB_NPINS)
        ? (int)((AP_GPIO->swporta_dr >> pin) & 1u) : -1;
}

int stub_gpio_ddr_bit(gpio_pin_e pin)
{
    return (pin < STUB_NPINS)
        ? (int)((AP_GPIO->swporta_ddr >> pin) & 1u) : -1;
}

/* Load `n` FIFO samples into the fake DW12 register map, LEFT-
 * JUSTIFIED (x16) — exactly what the chip outputs (review B1) —
 * and set FIFO_SAMPLES (0x2F). Samples are the 12-bit values;
 * the loader shifts them into the 16-bit register slots. */
void stub_dw12_load_fifo_samples(const int16_t *x, const int16_t *y,
                                 const int16_t *z, uint8_t n)
{
    /* NOTE: the mock does NOT model FIFO pop — a second burst re-reads
     * the same samples. The driver never re-reads a burst. */
    if (n > 32) n = 32;
    for (uint8_t i = 0; i < n; i++) {
        uint8_t base = (uint8_t)(i * 6);
        int16_t lx = (int16_t)(x[i] << 4);
        int16_t ly = (int16_t)(y[i] << 4);
        int16_t lz = (int16_t)(z[i] << 4);
        s_fifo[base + 0] = (uint8_t)(lx & 0xFF);
        s_fifo[base + 1] = (uint8_t)((lx >> 8) & 0xFF);
        s_fifo[base + 2] = (uint8_t)(ly & 0xFF);
        s_fifo[base + 3] = (uint8_t)((ly >> 8) & 0xFF);
        s_fifo[base + 4] = (uint8_t)(lz & 0xFF);
        s_fifo[base + 5] = (uint8_t)((lz >> 8) & 0xFF);
    }
    s_fifo_n = n;
    s_regs[0x2F] = n;  /* FIFO_SAMPLES (direct reads serve the map) */
}
