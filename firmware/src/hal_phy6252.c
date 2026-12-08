/* hal_phy6252.c — THE ONLY file that calls the Phyplus SDK.
 *
 * Target build (Keil): includes the real SDK headers; every call below
 * cites the header it comes from, and the full verified/unverified list
 * is in docs/SDK_NOTES.md. Any wrapper whose SDK call could NOT be
 * verified is a stub returning an error — search this file for
 * "UNVERIFIED" before trusting it on hardware.
 *
 * Host syntax check: compiled with -fsyntax-only against
 * host/stubs/sdk/ (minimal stub headers with the same declarations).
 * Never link this file into a host test binary.
 */
#include "hal_phy6252.h"

#ifdef COLLAR_HOST_TEST
#error "hal_phy6252.c is target-only; host tests use host/stubs/hal_stub.c"
#endif

#include "clock.h"      /* WaitUs, hal_systick, hal_rtc_clock_config */
#include "adc.h"        /* hal_adc_*, hal_adc_value_cal, ADC_CH1 */
#include "pwrmgr.h"     /* hal_pwrmgr_lock/unlock, hal_pwrmgr_RAM_retention */
#include "broadcaster.h"/* GAPRole_SetParameter, GAPROLE_* */
#include "ll.h"         /* LL_EXT_AdvEventNotice (fix round v4.5-fw-1, A8) */
#include "watchdog.h"    /* watchdog_config, hal_watchdog_feed, WDG_8S */
#include "gap.h"        /* GAP_SetParamValue, GAP_ADTYPE_ADV_NONCONN_IND */
#include "uart.h"       /* hal_uart_init/deinit/send_buff, uart_Cfg_t */
#include "OSAL.h"       /* osal_set_event, SUCCESS */
#include "OSAL_Timers.h"/* osal_start/stop_timerEx */
#include "osal_snv.h"   /* osal_snv_read/write */
#include "fs.h"         /* hal_fs_get_free_size (fix round v4.4-fw-3) */
#include "hal_gpio_fast.h" /* P31/UART-park direct-DDR helpers (fw-3) */

/* LED: moved to hal_gpio_fast.c (GPIO-only, host-testable).
 * P18 drives D1+R4, ACTIVE-LOW (netlist-verified, review B2).
 * P31 (VBAT_EN) also lives in hal_gpio_fast.c now (fix round
 * v4.4-fw-3, audit #1): the old hal_vbat_en_idle() here used
 * hal_gpio_pin_init(INPUT) on an OUTPUT pin, which the SDK refuses
 * (gpio.c:238) — P31 stayed driven LOW. See hal_gpio_fast.c. */

/* ---- 32 kHz clock (fix round v4.4-fw-3, audit #6) ----
 * P16/P17 are UNCONNECTED on the PB-03F (no 32.768 kHz crystal), so
 * the RTC/BLE sleep clock MUST be the internal RC oscillator:
 * hal_rtc_clock_config(CLK_32K_RCOSC) (clock.h:45-48, clock.c:134:
 * CLK_32K_XTAL = 0, CLK_32K_RCOSC = 1; the XTAL branch is the one
 * that touches P16/P17). The firmware NEVER called this before —
 * the BLE stack's sleep timing ran on whatever the SDK example's
 * default was. Call once, first, in collar_Init (before GAP start).
 * Keil bring-up check: if advertising never appears after a
 * successful flash, or the systick drifts, this call is the first
 * suspect (docs/SDK_NOTES.md, docs/BUILD.md §7). NOTE: this is the
 * 32 kHz RTC clock, NOT the 16 MHz main crystal (SYS_CLK_XTAL_16M,
 * different pins) — do not confuse them. */
void hal_clock_init_32k(void)
{
    hal_rtc_clock_config(CLK_32K_RCOSC);
}

void hal_delay_us(uint32_t us)
{
    WaitUs(us);  /* clock.h — hardware-timer delay, not a cycle loop */
}

uint32_t hal_now_ms(void)
{
    /* hal_systick() returns osal_sys_tick; hal_ms_intv() (clock.c)
     * converts ticks to ms as tick * 625 / 1000, i.e. one tick = 625 us.
     * UNVERIFIED: no datasheet statement found for the PB-03F default
     * systick rate — bench-check against a stopwatch (SDK_NOTES.md). */
    return (uint32_t)(((uint64_t)hal_systick() * 625u) / 1000u);
}

/* VBAT_EN (P31) lives in hal_gpio_fast.c (fix round v4.4-fw-3,
 * audit #1) — direct DDR, never hal_gpio_pin_init(INPUT) on an
 * OUTPUT pin (SDK gpio.c:238 refuses it). See hal_gpio_fast.h. */

/* ---- ADC (P23, ADC_CH1) ----
 * NEEDS BENCH VERIFICATION: the polling-mode flow below was read
 * from adc.c + the SDK polling demo (example/peripheral/adc/source/
 * adc_poilling_demo.c:258-261) but never run. THE DEMO'S SEQUENCE
 * IS THE FIX (v4.4-fw-3, audit #6): hal_adc_start(POLLING_MODE)
 * then hal_adc_value_read(ch) — the value_read call is what polls
 * the IRQ status and fires the evt_handler SYNCHRONOUSLY.
 * v4.4-fw-2 NEVER called hal_adc_value_read(): it started the ADC
 * and waited 5 ms for a callback that in POLLING_MODE can never
 * fire (hal_adc_start disables the ADCC NVIC in that mode, adc.c),
 * so every VBAT read would have timed out (-3) on hardware and the
 * guard would have had NO voltage at all. The bounded WaitUs poll
 * is replaced by the single value_read call; the handler runs
 * inside it, so s_adc_done is set on return. (a) whether
 * hal_gpio_cfg_analog_io(P23) is needed before conversion (included
 * here — the SDK's analog-io enable, gpio.h); (b) the evt
 * data/size semantics (adc_Evt_t.size is a sample count, 60 for
 * this channel: (MAX_ADC_SAMPLE_SIZE-2)<<1; the handler caps at
 * the 32-entry buffer, and hal_adc_value_cal averages the 32 it
 * gets — the first 32 of 60 samples, same distribution); (c) that
 * hal_adc_stop() clears the busy flag so the next read can
 * reconfigure. If the callback still never fires, the read returns
 * -3 and the app treats it as "do not change guard state".
 * Conversion: hal_adc_value_cal(ch, buf, size, high_resol=0,
 * diff_mode=0) returns volts in low-res mode (adc_Lambda[P23] =
 * 4308639 -> FS ~3.45 V, adc.c, verified). */
static volatile uint8_t s_adc_done = 0;
static uint16_t s_adc_buf[32];
static uint8_t s_adc_n = 0;
static uint8_t s_adc_configured = 0;

static void hal_adc_evt_handler(adc_Evt_t *pev)
{
    uint8_t n;
    if (pev == NULL || pev->data == NULL) { s_adc_done = 1; return; }
    n = pev->size;
    if (n > 32) n = 32;
    for (uint8_t i = 0; i < n; i++) s_adc_buf[i] = pev->data[i];
    s_adc_n = n;
    s_adc_done = 1;
}

int hal_vbat_adc_read_mv(int32_t *mv_out)
{
    float volts;
    if (mv_out == NULL) return -1;
    if (!s_adc_configured) {
        adc_Cfg_t cfg;
        cfg.channel = (uint8_t)(1u << ADC_CH1);  /* BIT(3): P23 single-end */
        cfg.is_continue_mode = 0;
        cfg.is_differential_mode = 0;
        cfg.is_high_resolution = 0;  /* low-res: lambda-scaled volts */
        hal_adc_init();
        (void)hal_gpio_cfg_analog_io(collar_gpio_pin(PIN_VBAT_ADC),
                                     Bit_ENABLE);
        if (hal_adc_config_channel(cfg, hal_adc_evt_handler) != 0)
            return -2;
        s_adc_configured = 1;
    }
    s_adc_done = 0;
    s_adc_n = 0;
    hal_pwrmgr_lock(MOD_ADCC);
    if (hal_adc_start(POLLING_MODE) != 0) {
        hal_pwrmgr_unlock(MOD_ADCC);
        return -2;
    }
    /* Polling-mode read (SDK demo sequence, adc_poilling_demo.c):
     * hal_adc_value_read() polls the conversion-complete IRQ status
     * itself and fires the evt_handler SYNCHRONOUSLY, so on return
     * s_adc_done is set. Do NOT wait on a callback here: in
     * POLLING_MODE the ADCC NVIC is disabled (adc.c), so no
     * interrupt can fire it — v4.4-fw-2's WaitUs poll waited for a
     * callback that could never arrive. hal_adc_value_read() blocks
     * inside the SDK until the IRQ status bit sets (its own while
     * loop); a conversion of ~30 samples at 80-320 kHz finishes in
     * well under 1 ms. If the handler still did not run, -3. */
    hal_adc_value_read(ADC_CH1);
    (void)hal_adc_stop();
    hal_pwrmgr_unlock(MOD_ADCC);
    if (!s_adc_done || s_adc_n == 0) return -3;
    volts = hal_adc_value_cal(ADC_CH1, s_adc_buf, s_adc_n, 0, 0);
    *mv_out = (int32_t)(volts * 1000.0f + 0.5f);
    return 0;
}

/* ---- Factory-cal UART (fix #7): UART0, P9 TX / P10 RX, 115200 baud ----
 * The RX handler runs in interrupt context: it copies the event's
 * bytes into the ring and posts the app's event. It never blocks,
 * never allocates, and never touches the parser. Bytes that arrive
 * while the ring is full are DROPPED (the bench operator re-sends
 * the line; a CAL line is 4 bytes, the ring is 64).
 * Single-producer (ISR writes head) / single-consumer (task reads
 * tail) on volatile indices; on the Cortex-M0 the 8-bit index
 * accesses are single instructions, so no lock is needed. */
#define HAL_CAL_UART_RING 64
static uint8_t s_cal_ring[HAL_CAL_UART_RING];
static volatile uint8_t s_cal_head = 0;
static volatile uint8_t s_cal_tail = 0;
static uint8_t s_cal_task_id = 0;
static uint16_t s_cal_event = 0;
static uint8_t s_cal_uart_on = 0;

static void hal_cal_uart_evt_handler(uart_Evt_t *pev)
{
    uint8_t i;
    if (pev == NULL || pev->type != UART_EVT_TYPE_RX_DATA
        || pev->data == NULL)
        return;
    for (i = 0; i < pev->len; i++) {
        /* Ring indices wrap at HAL_CAL_UART_RING (64, a power of 2):
         * mask, do NOT rely on the uint8_t 256-wrap. */
        uint8_t next = (uint8_t)((s_cal_head + 1u)
                                 & (HAL_CAL_UART_RING - 1u));
        if (next == s_cal_tail) break;  /* ring full — drop the rest */
        s_cal_ring[s_cal_head] = pev->data[i];
        s_cal_head = next;
    }
    (void)osal_set_event(s_cal_task_id, s_cal_event);
}

int hal_factory_uart_init(uint8_t task_id, uint16_t event)
{
    uart_Cfg_t cfg;
    if (s_cal_uart_on) return -2;  /* already on */
    cfg.tx_pin = collar_gpio_pin(PIN_UART_TX);
    cfg.rx_pin = collar_gpio_pin(PIN_UART_RX);
    cfg.rts_pin = GPIO_DUMMY;
    cfg.cts_pin = GPIO_DUMMY;
    cfg.baudrate = 115200u;
    cfg.use_fifo = true;
    cfg.hw_fwctrl = false;
    cfg.use_tx_buf = false;
    cfg.parity = false;
    cfg.evt_handler = hal_cal_uart_evt_handler;
    s_cal_task_id = task_id;
    s_cal_event = event;
    s_cal_head = 0;
    s_cal_tail = 0;
    if (hal_uart_init(cfg, UART0) != 0) return -1;
    s_cal_uart_on = 1;
    return 0;
}

int hal_factory_uart_deinit(void)
{
    int rc;
    if (!s_cal_uart_on) return 0;
    s_cal_uart_on = 0;
    rc = hal_uart_deinit(UART0);
    /* Park P9/P10 (fix round v4.4-fw-3, N4): hal_uart_deinit() only
     * disables the UART mux (uart.c: uart_hw_deinit) and leaves the
     * pins as they were — P9 (TX) an output that could float/drive
     * in sleep. Direct-DDR park + pull-downs (hal_gpio_fast.c):
     * pin_init(INPUT) on the TX output would hit the gpio.c:238
     * refusal, the same bug as P31. */
    hal_uart_pins_park();
    return rc;
}

int hal_factory_uart_send(const uint8_t *buf, uint16_t len)
{
    if (!s_cal_uart_on || buf == NULL) return -1;
    return hal_uart_send_buff(UART0, (uint8_t *)buf, len);
}

uint16_t hal_factory_uart_read(uint8_t *buf, uint16_t len)
{
    uint16_t n = 0;
    if (buf == NULL) return 0;
    while (n < len && s_cal_tail != s_cal_head) {
        buf[n++] = s_cal_ring[s_cal_tail];
        s_cal_tail = (uint8_t)((s_cal_tail + 1u)
                               & (HAL_CAL_UART_RING - 1u));
    }
    return n;
}

/* ---- GPIO interrupts ---- */
#define HAL_IRQ_MAX 4
typedef struct {
    gpio_pin_e pin;
    uint8_t task_id;
    uint16_t event;
    uint8_t rising;  /* fire on rising edge (1) or falling (0) */
    uint8_t used;
} hal_irq_t;
static hal_irq_t s_irqs[HAL_IRQ_MAX];

static void hal_gpio_isr(gpio_pin_e pin, gpio_polarity_e type)
{
    for (int i = 0; i < HAL_IRQ_MAX; i++) {
        if (!s_irqs[i].used || s_irqs[i].pin != pin) continue;
        if ((s_irqs[i].rising && type == POL_RISING)
                || (!s_irqs[i].rising && type == POL_FALLING))
            (void)osal_set_event(s_irqs[i].task_id, s_irqs[i].event);
    }
}

int hal_gpio_irq_register(uint8_t p_number, uint8_t rising,
                         uint8_t task_id, uint16_t event)
{
    gpio_pin_e pin = collar_gpio_pin(p_number);
    int slot = -1;
    if (pin == GPIO_DUMMY) return -1;
    for (int i = 0; i < HAL_IRQ_MAX; i++)
        if (!s_irqs[i].used) { slot = i; break; }
    if (slot < 0) return -2;
    (void)hal_gpio_pin_init(pin, GPIO_INPUT);
    hal_gpio_pull_set(pin, GPIO_FLOATING);
    s_irqs[slot].pin = pin;
    s_irqs[slot].task_id = task_id;
    s_irqs[slot].event = event;
    s_irqs[slot].rising = rising ? 1 : 0;
    s_irqs[slot].used = 1;
    /* Same ISR for both edges; it filters on the reported polarity. */
    return hal_gpioin_register(pin, hal_gpio_isr, hal_gpio_isr);
}

int hal_gpio_retention_register(uint8_t p_number)
{
    return hal_gpioretention_register(collar_gpio_pin(p_number));
}

int hal_gpio_retention_unregister(uint8_t p_number)
{
    return hal_gpioretention_unregister(collar_gpio_pin(p_number));
}

/* Wake-on-pin for deep sleep (INT1/INT2). Target: hal_gpio_wakeup_set()
 * (gpio.h). */
int hal_gpio_wakeup_enable(uint8_t p_number, uint8_t rising)
{
    hal_gpio_wakeup_set(collar_gpio_pin(p_number),
                        rising ? POL_RISING : POL_FALLING);
    return 0;
}

/* ---- OSAL ---- */
uint8_t hal_timer_start(uint8_t task_id, uint16_t event, uint32_t timeout_ms)
{
    return osal_start_timerEx(task_id, event, timeout_ms);
}

uint8_t hal_timer_stop(uint8_t task_id, uint16_t event)
{
    return osal_stop_timerEx(task_id, event);
}

uint8_t hal_event_set(uint8_t task_id, uint16_t event)
{
    return osal_set_event(task_id, event);
}

/* ---- power manager ---- */
int hal_pwrmgr_lock_app(void) { return hal_pwrmgr_lock(MOD_USR0); }
int hal_pwrmgr_unlock_app(void) { return hal_pwrmgr_unlock(MOD_USR0); }

int hal_pwrmgr_ram_retention(uint32_t sram_mask)
{
    return hal_pwrmgr_RAM_retention(sram_mask);
}

int hal_pwrmgr_retain_all_sram(void)
{
    return hal_pwrmgr_RAM_retention(RET_SRAM0 | RET_SRAM1 | RET_SRAM2);
}

/* ---- GAP broadcaster ---- */
int hal_gap_init(uint8_t task_id)
{
    GAPRole_Init(task_id);
    return 0;
}

int hal_gap_start(void)
{
    gapRolesCBs_t cb;
    cb.pfnStateChange = NULL;
    cb.pfnRssiRead = NULL;
    return (GAPRole_StartDevice(&cb) == SUCCESS) ? 0 : -2;
}

/* Advert-end notification (fix round v4.5-fw-1, A8 / guard B7).
 * LL_EXT_AdvEventNotice(taskID, taskEvent) (SDK ll.h:2160-2178):
 * "enable or disable a notification to the specified task using
 * the specified task event whenever a Adv event ends. A non-zero
 * taskEvent value is taken to be 'enable', while a zero valued
 * taskEvent is taken to be 'disable'." Returns LL_STATUS_SUCCESS
 * (0x00) or LL_STATUS_ERROR_BAD_PARAMETER. This is an LL-level API
 * — it is NOT the GAP-role callback table (gapRolesCBs_t has only
 * pfnStateChange/pfnRssiRead, which is why fw-3 concluded no
 * callback exists). Caveat, stated honestly: the header alone does
 * not prove the notification fires for LEGACY (non-connectable)
 * advertising on this stack — the semantics are "whenever an Adv
 * event ends", and the broadcaster's legacy adverts ARE Adv events,
 * but the bench (T3) must confirm the event actually arrives once
 * per advert on hardware. If it does not arrive, the app is
 * unaffected: the guard keeps the app-level radio stamp
 * (collar_refresh_adv) as the tx_recent source, and the 150 ms
 * drop + 2-sample rule stand. */
int hal_adv_end_notice_enable(uint8_t task_id, uint16_t event)
{
    return (LL_EXT_AdvEventNotice(task_id, event)
            == LL_STATUS_SUCCESS) ? 0 : -2;
}

int hal_gap_set_adv_type_nonconn(void)
{
    uint8_t adv_type = GAP_ADTYPE_ADV_NONCONN_IND;
    return (GAPRole_SetParameter(GAPROLE_ADV_EVENT_TYPE,
                                 sizeof(adv_type), &adv_type)
            == SUCCESS) ? 0 : -2;
}

int hal_gap_set_off_time_ms(uint16_t off_ms)
{
    return (GAPRole_SetParameter(GAPROLE_ADVERT_OFF_TIME,
                                 sizeof(off_ms), &off_ms)
            == SUCCESS) ? 0 : -2;
}

void hal_msg_drain(uint8_t task_id)
{
    uint8_t *msg;
    while ((msg = osal_msg_receive(task_id)) != NULL)
        (void)osal_msg_deallocate(msg);
}

int hal_adv_set_payload(const uint8_t *adv, uint8_t len)
{
    if (adv == NULL || len > 31) return -1;
    return (GAPRole_SetParameter(GAPROLE_ADVERT_DATA, len,
                                 (void *)adv) == SUCCESS) ? 0 : -2;
}

int hal_adv_enable(uint8_t enable)
{
    uint8_t en = enable ? 1 : 0;
    return (GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(en),
                                 &en) == SUCCESS) ? 0 : -2;
}

int hal_adv_set_interval_ms(uint16_t interval_ms)
{
    /* 0.625 ms units; 10000 ms -> 16000 units (uint16 max 16384). */
    uint16_t units = (uint16_t)(((uint32_t)interval_ms * 8u) / 5u);
    int rc = 0;
    /* UNVERIFIED which pair the broadcaster path uses (SDK_NOTES.md):
     * set both the general- and limited-discoverable pairs. */
    if (GAP_SetParamValue(TGAP_GEN_DISC_ADV_INT_MIN, units) != SUCCESS)
        rc = -2;
    if (GAP_SetParamValue(TGAP_GEN_DISC_ADV_INT_MAX, units) != SUCCESS)
        rc = -2;
    if (GAP_SetParamValue(TGAP_LIM_DISC_ADV_INT_MIN, units) != SUCCESS)
        rc = -2;
    if (GAP_SetParamValue(TGAP_LIM_DISC_ADV_INT_MAX, units) != SUCCESS)
        rc = -2;
    return rc;
}

/* ---- persistence ---- */
int hal_snv_read(uint8_t id, uint8_t len, void *buf)
{
    if (buf == NULL) return -1;
    return (osal_snv_read((osalSnvId_t)id, (osalSnvLen_t)len, buf)
            == SUCCESS) ? 0 : -2;
}

int hal_snv_write(uint8_t id, uint8_t len, const void *buf)
{
    if (buf == NULL) return -1;
    return (osal_snv_write((osalSnvId_t)id, (osalSnvLen_t)len,
                           (void *)buf) == SUCCESS) ? 0 : -2;
}

/* ---- flash free space (fix round v4.4-fw-3, audit #2) ----
 * hal_fs_get_free_size() (fs.h:214) — the app queries it BEFORE
 * every save so a write that would trigger inline GC
 * (osal_snv.c:108-118: GC runs when free_size < len+32) is
 * deferred instead of running on a possibly cold rail. See
 * flash_store.h (flash_store_save_checked) and docs/SDK_NOTES.md. */
int hal_fs_free_size(uint32_t *free_size_out)
{
    if (free_size_out == NULL) return -1;
    return (hal_fs_get_free_size(free_size_out) == 0) ? 0 : -2;
}

/* Raw-flash wrappers hal_flash_read/write/erase_sector: DELETED
 * (review B13) — the names duplicate the SDK's own hal_flash_*
 * (flash.h) and the Keil link fails with duplicate symbols
 * (L6200E). They were unused; flash_store.c uses SNV. Do NOT
 * re-add raw-flash access without a linker-reserved region. */

/* ---- watchdog (fix #4) ----
 * WDG_8S (8 s), polling mode (SDK default): on expiry the chip
 * resets — there is no interrupt to service. The app feeds it
 * only from the FIFO drain path (after a successful drain, i.e.
 * while windows are being completed); the 10 s tick must NOT feed
 * it, because a 10 s feeder cannot keep an 8 s watchdog alive and
 * would mask a real stall with spurious resets. Enable it only
 * AFTER the start delay (fix #5): a 0-10 s start delay with an
 * 8 s watchdog enabled at boot would reset the collar before it
 * ever advertises. The caller is collar_Init's start handler. */
void hal_watchdog_start(void)
{
    (void)watchdog_config(WDG_8S);
}

void hal_watchdog_kick(void)
{
    hal_watchdog_feed();
}

/* ---- Bluetooth address (fix #5) ---- */
int hal_get_bd_addr(uint8_t addr[6])
{
    if (addr == NULL) return -1;
    /* GAPROLE_BD_ADDR is read-only, 6 bytes, read from the
     * controller (broadcaster.h:55). */
    return (GAPRole_GetParameter(GAPROLE_BD_ADDR, addr)
            == SUCCESS) ? 0 : -2;
}
