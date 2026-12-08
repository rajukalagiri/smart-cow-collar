/* i2c_bb.c — bit-banged I2C master. See i2c_bb.h for the timing note and
 * for why the SDK's i2c_io.c is not used.
 *
 * Bus model: SCL/SDA are released (input, floating) when idle/high and
 * driven low (output, 0) when low. Every half-bit is hal_delay_us().
 * Clock stretching is honoured: after releasing SCL the driver waits
 * (bounded) for SCL to actually read high before proceeding.
 *
 * FAST PATH (review a9, fix #8): direction is set ONCE at init
 * (hal_i2c_fast_init) and toggled per edge with direct AP_GPIO
 * register writes (hal_gpio_fast.h). The old code called
 * hal_gpio_pin_init() on EVERY edge — not just slow: the SDK REFUSES
 * pin_init(INPUT) on a pin already assigned OUTPUT (gpio.c:238), so
 * the old release() never released the line on real hardware and the
 * bus wedged after the first low. hal_gpio_write() is also avoided
 * here (it re-runs pin_init internally).
 */
#include "i2c_bb.h"
#include "collar.h"
#include "hal_gpio_fast.h"

/* Resolved from collar.h at init through collar_gpio_pin() — never pass
 * a collar.h PIN_* number straight to hal_gpio_*: the SDK enum values
 * differ (GPIO_P11 = 7, not 11). See the PIN-NUMBER TRAP in
 * hal_phy6252.h. */
static gpio_pin_e s_scl = GPIO_DUMMY;
static gpio_pin_e s_sda = GPIO_DUMMY;

static void scl_low(void)     { hal_i2c_scl_low(); }
static void scl_release(void) { hal_i2c_scl_release(); }
static void sda_low(void)     { hal_i2c_sda_low(); }
static void sda_release(void) { hal_i2c_sda_release(); }

static uint8_t scl_read(void) { return hal_gpio_read(s_scl) ? 1 : 0; }
static uint8_t sda_read(void) { return hal_gpio_read(s_sda) ? 1 : 0; }

static void half(void) { hal_delay_us(I2C_BB_HALF_US); }

/* Wait (bounded) for SCL to read high — clock stretching. */
static int scl_wait_high(void)
{
    uint32_t waited = 0;
    while (!scl_read()) {
        if (waited >= I2C_BB_STRETCH_US) return -3;
        hal_delay_us(1);
        waited++;
    }
    return 0;
}

static void i2c_restart(void);  /* repeated START (defined below) */

static void i2c_start(void)
{
    /* FRESH START (transaction begin, bus idle after the previous
     * STOP): re-assert DDR after a possible sleep reset (2 register
     * writes). The bus is idle here (SCL/SDA already high), so
     * clearing DDR changes no line level and masks no edge. */
    hal_i2c_fast_reinit();
    i2c_restart();
}

static void i2c_restart(void)
{
    /* REPEATED START (mid-transaction, SCL is LOW after the previous
     * byte): do NOT touch DDR here. hal_i2c_fast_reinit() clears the
     * SCL DDR bit, which would release SCL and MASK the fall from
     * the previous byte's trailing scl_low() — the slave would never
     * consume the ACK and would miss this START. (A sleep reset
     * cannot happen mid-transaction: the CPU is awake running it.)
     * The half-bit after sda_release() is what lets the bus (and
     * the host slave model) observe that fall before SCL rises —
     * it is also a legal START setup time (t_SU;STA >= 0.6 us). */
    sda_release();
    half();
    scl_release();
    half();
    sda_low();   /* START: SDA falls while SCL is high */
    half();
    scl_low();
}

static void i2c_stop(void)
{
    sda_low();
    half();
    scl_release();
    (void)scl_wait_high();
    half();
    sda_release();  /* STOP: SDA rises while SCL is high */
    half();
}

/* Clock out one byte, MSB first. Returns 0 if the slave ACKed (SDA low
 * on the 9th clock), -2 on NACK. */
static int i2c_write_byte(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        if ((b >> i) & 1) sda_release();
        else sda_low();
        half();
        scl_release();
        if (scl_wait_high() != 0) return -3;
        half();
        scl_low();
    }
    /* 9th clock: release SDA, slave pulls it low for ACK. */
    sda_release();
    half();
    scl_release();
    if (scl_wait_high() != 0) return -3;
    half();
    int ack = (sda_read() == 0) ? 0 : -2;
    scl_low();
    return ack;
}

/* Clock in one byte, MSB first. `ack` = 1: ACK the byte (more to come);
 * 0: NACK it (last byte). */
static uint8_t i2c_read_byte(int ack)
{
    uint8_t b = 0;
    sda_release();
    for (int i = 7; i >= 0; i--) {
        half();
        scl_release();
        if (scl_wait_high() != 0) { scl_low(); return 0; }
        half();
        if (sda_read()) b |= (uint8_t)(1u << i);
        scl_low();
    }
    if (ack) sda_low();
    else sda_release();
    half();
    scl_release();
    (void)scl_wait_high();
    half();
    scl_low();
    sda_release();
    return b;
}

int i2c_bb_init(void)
{
    s_scl = collar_gpio_pin(PIN_I2C_SCL);
    s_sda = collar_gpio_pin(PIN_I2C_SDA);
    if (s_scl == GPIO_DUMMY || s_sda == GPIO_DUMMY) return -1;
    /* Direction set once here (fast path); the bus is checked idle. */
    if (hal_i2c_fast_init() != 0) return -1;
    return 0;
}

int i2c_bb_write_reg(uint8_t addr, uint8_t reg, uint8_t val)
{
    int rc;
    i2c_start();
    rc = i2c_write_byte((uint8_t)((addr << 1) | 0));
    if (rc != 0) { i2c_stop(); return rc; }
    rc = i2c_write_byte(reg);
    if (rc != 0) { i2c_stop(); return rc; }
    rc = i2c_write_byte(val);
    i2c_stop();
    return rc;
}

int i2c_bb_read_reg(uint8_t addr, uint8_t reg, uint8_t *val)
{
    if (val == NULL) return -1;
    return i2c_bb_read_multi(addr, reg, val, 1);
}

int i2c_bb_read_multi(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len)
{
    int rc;
    if (buf == NULL || len == 0) return -1;
    i2c_start();
    rc = i2c_write_byte((uint8_t)((addr << 1) | 0));
    if (rc != 0) { i2c_stop(); return rc; }
    rc = i2c_write_byte(reg);
    if (rc != 0) { i2c_stop(); return rc; }
    i2c_restart();  /* repeated START (mid-transaction, no DDR touch) */
    rc = i2c_write_byte((uint8_t)((addr << 1) | 1));
    if (rc != 0) { i2c_stop(); return rc; }
    for (uint8_t i = 0; i < len; i++)
        buf[i] = i2c_read_byte(i + 1 < len ? 1 : 0);
    i2c_stop();
    return 0;
}
