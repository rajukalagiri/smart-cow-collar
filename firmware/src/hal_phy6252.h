/* hal_phy6252.h — the ONLY header through which collar code touches the
 * Phyplus SDK (and, on host, the ONLY header that stands in for it).
 *
 * Two builds:
 *   - Target (Keil uVision + ARM Compiler 5): the Keil project adds the
 *     SDK include paths; "gpio.h" etc. below resolve to the real SDK
 *     headers in ~/workspace/collar-fw/sdk. hal_phy6252.c (target) calls
 *     the SDK functions directly. See docs/SDK_NOTES.md for the verified
 *     call list.
 *   - Host (gcc, host/Makefile): -Ihost/stubs/sdk provides minimal stub
 *     headers with the SAME declarations/signatures, used only for
 *     -fsyntax-only checks and the host tests. They are NOT the SDK.
 *
 * ------------------------------------------------------------------
 * PIN-NUMBER TRAP — read this before touching any GPIO call.
 * collar.h PIN_* values are PB-03F GPIO *P-numbers* (P11 = 11, P14 = 14,
 * P23 = 23 ...). The SDK gpio_pin_e enum uses DIFFERENT values:
 * GPIO_P11 = 7, GPIO_P14 = 8, GPIO_P23 = 14, GPIO_P24 = 15, GPIO_P31 = 19,
 * GPIO_P32 = 20, GPIO_P18 = 12, GPIO_P7 = 4, GPIO_P34 = 22, GPIO_P02 = 2,
 * GPIO_P03 = 3 (sdk/components/driver/gpio/gpio.h, verified).
 * Passing a collar.h PIN_* value straight to an SDK hal_gpio_* call
 * drives the WRONG pin (e.g. 11 = GPIO_P17, the crystal pin). Every
 * collar-code GPIO access MUST go through collar_gpio_pin() below, which
 * translates a P-number to the SDK enum. The portable sources (i2c_bb.c,
 * dw12.c, app_main.c) never call an SDK function directly; they call the
 * hal_* wrappers declared here, which do the translation.
 * ------------------------------------------------------------------
 *
 * The small GPIO/delay HAL that i2c_bb.c depends on is in
 * hal_gpio_fast.h (fast path: hal_i2c_fast_init/scl/sda + hal_delay_us
 * + hal_gpio_read). i2c_bb.c never calls hal_gpio_pin_init() per edge
 * (review a9) and never calls an SDK function directly; direction
 * changes go through hal_gpio_fast.c, which does the translation via
 * collar_gpio_pin(PIN_*).
 */
#ifndef HAL_PHY6252_H
#define HAL_PHY6252_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "collar.h"
#include "gpio.h"   /* SDK gpio.h on target; host/stubs/sdk/gpio.h on host */

/* Translate a collar.h P-number (11, 14, 23, ...) to the SDK gpio_pin_e
 * (7, 8, 14, ...). Unknown P-numbers map to GPIO_DUMMY so a bad pin can
 * never silently drive a real one. */
static inline gpio_pin_e collar_gpio_pin(uint8_t p_number)
{
    switch (p_number) {
    case 2:  return GPIO_P02;
    case 3:  return GPIO_P03;
    case 7:  return GPIO_P07;
    case 9:  return GPIO_P09;
    case 10: return GPIO_P10;
    case 11: return GPIO_P11;
    case 14: return GPIO_P14;
    case 15: return GPIO_P15;
    case 16: return GPIO_P16;
    case 17: return GPIO_P17;
    case 18: return GPIO_P18;
    case 20: return GPIO_P20;
    case 23: return GPIO_P23;
    case 24: return GPIO_P24;
    case 25: return GPIO_P25;
    case 26: return GPIO_P26;
    case 27: return GPIO_P27;
    case 31: return GPIO_P31;
    case 32: return GPIO_P32;
    case 33: return GPIO_P33;
    case 34: return GPIO_P34;
    case 0:  return GPIO_P00;
    case 1:  return GPIO_P01;
    default: return GPIO_DUMMY;
    }
}

/* OSAL SYS_EVENT_MSG value (SDK comdef.h, verified: 0x8000). The app
 * needs it to drain messages; it comes from here, not an SDK include,
 * so app_main.c stays SDK-free. */
#define HAL_SYS_EVENT_MSG 0x8000u

/* Microsecond delay. Target: SDK WaitUs() (clock.h) — a hardware-timer
 * delay, NOT a CPU-cycle loop, so its accuracy does not depend on the
 * CPU clock (see i2c_bb.h timing note). Host: stub, counts calls. */
void hal_delay_us(uint32_t us);

/* Millisecond clock (monotonic, wraps at 2^32 ms ~49.7 days).
 * Target: hal_systick() (clock.h) scaled by the SDK's own conversion
 * (hal_ms_intv() uses tick * 625 / 1000, i.e. one systick = 625 us).
 * UNVERIFIED: the 625 us tick assumption is read from clock.c, not from
 * a datasheet statement about the PB-03F default clock; bench-check
 * hal_now_ms() against a stopwatch on first bring-up (docs/SDK_NOTES.md).
 * All collar time comparisons use unsigned wrap-safe subtraction. */
uint32_t hal_now_ms(void);

/* ------------------------------------------------------------ LED (P18)
 * Moved to hal_gpio_fast.h (GPIO-only, host-testable): hal_led_init(),
 * hal_led_on(), hal_led_off(). P18 is ACTIVE-LOW (review B2). */

/* -------------------------------------------------- VBAT divider (P31/P23)
 * hal_vbat_en_init() : configure P31 once (OUTPUT, DR 0, idle high-Z).
 * hal_vbat_en_low()  : drive P31 LOW (sample the divider).
 * hal_vbat_en_idle() : P31 high-Z input, floating (idle; a stuck-LOW P31
 *                      draws 1.8 uA through R13/R14 — README §3.3).
 *   IMPLEMENTATIONS live in hal_gpio_fast.c (fix round v4.4-fw-3,
 *   audit #1): direct DDR writes, NEVER hal_gpio_pin_init(INPUT) on
 *   an OUTPUT pin (SDK gpio.c:238 refuses it). Declarations stay
 *   here so the app includes only this header.
 * hal_vbat_adc_read_mv(): one ADC conversion of P23 (ADC_CH1, low-res,
 *   single-ended) -> pin voltage in mV, via hal_adc_value_cal().
 *   FIXED in v4.4-fw-3 (audit #6): the polling-mode sequence is
 *   hal_adc_start(POLLING_MODE) then hal_adc_value_read(ADC_CH1)
 *   (SDK demo adc_poilling_demo.c:258-259) — the value_read call is
 *   what fires the handler; v4.4-fw-2 waited for a callback that in
 *   POLLING_MODE can never fire (ADCC NVIC disabled). Still NEEDS
 *   BENCH VERIFICATION (docs/SDK_NOTES.md). The caller multiplies
 *   by VBAT_DIVIDER_NUM (2) and subtracts the stored calibration offset.
 *   Returns 0 on success, <0 on error. */
void hal_vbat_en_init(void);
void hal_vbat_en_low(void);
void hal_vbat_en_idle(void);
int  hal_vbat_adc_read_mv(int32_t *mv_out);

/* ---- 32 kHz clock (fix round v4.4-fw-3, audit #6) ----
 * hal_clock_init_32k(): hal_rtc_clock_config(CLK_32K_RCOSC)
 * (clock.h). P16/P17 are unconnected on the PB-03F, so the RTC/BLE
 * sleep clock must be the internal RC oscillator, not the 32 kHz
 * crystal. Call once, first, in collar_Init, before GAP start. */
void hal_clock_init_32k(void);

/* ------------------------------------------- factory-cal UART (fix #7)
 * UART0 on P9 (TX) / P10 (RX), 115200 baud, 8N1, no flow control,
 * for the bench CAL/VER commands (factory_cal.h). Enabled only for
 * the first 60 s after boot (the app de-inits it — zero field power
 * cost afterwards), one-shot per boot.
 *   hal_factory_uart_init(task_id, event): hal_uart_init() with an
 *     RX-event handler; received bytes go into a 64-byte ring and
 *     the handler posts `event` to `task_id` (same pattern as the
 *     GPIO IRQ dispatch below). Returns 0 on success.
 *   hal_factory_uart_read(buf, len): drain up to len bytes from the
 *     ring (0 = empty). Single-producer (ISR) / single-consumer
 *     (task) on volatile head/tail indices; the UART RX FIFO is
 *     16 bytes, so an event never carries more than 16 bytes.
 *   hal_factory_uart_send(buf, len): hal_uart_send_buff().
 *   hal_factory_uart_deinit(): hal_uart_deinit(UART0).
 * NEEDS BENCH VERIFICATION: the RX-event flow (evt_handler firing
 * with UART_EVT_TYPE_RX_DATA, data/len semantics) was read from
 * uart.h/uart.c, not run — confirm bytes arrive and the event posts
 * on first bring-up (docs/SDK_NOTES.md). */
int hal_factory_uart_init(uint8_t task_id, uint16_t event);
int hal_factory_uart_deinit(void);
int hal_factory_uart_send(const uint8_t *buf, uint16_t len);
uint16_t hal_factory_uart_read(uint8_t *buf, uint16_t len);

/* ------------------------------------------------------- GPIO interrupts
 * Register a pin interrupt that raises an OSAL event on the collar task.
 * Target: hal_gpioin_register() (gpio.h) with a small static ISR that
 * calls osal_set_event(task_id, event). Polarity: 1 = rising, 0 = falling.
 * Returns 0 on success, <0 on error. */
int hal_gpio_irq_register(uint8_t p_number, uint8_t rising,
                         uint8_t task_id, uint16_t event);
/* Retain a pin's output level across deep sleep (P31 LOW during the
 * 45 ms guard settle). Target: hal_gpioretention_register() (gpio.h). */
int hal_gpio_retention_register(uint8_t p_number);
int hal_gpio_retention_unregister(uint8_t p_number);
/* Wake-on-pin for deep sleep (INT1/INT2). Target: the SDK's
 * hal_gpio_wakeup_set() (gpio.h). Named differently from the SDK
 * function on purpose — a wrapper with the SDK's own name would call
 * itself. */
int hal_gpio_wakeup_enable(uint8_t p_number, uint8_t rising);

/* ------------------------------------------------------------- OSAL timer
 * Target: osal_start_timerEx() / osal_stop_timerEx() (OSAL_Timers.h).
 * timeout_ms is in milliseconds (OSAL timer unit). */
uint8_t hal_timer_start(uint8_t task_id, uint16_t event, uint32_t timeout_ms);
uint8_t hal_timer_stop(uint8_t task_id, uint16_t event);
/* Raise an OSAL event on a task from an ISR or plain code.
 * Target: osal_set_event() (OSAL.h). */
uint8_t hal_event_set(uint8_t task_id, uint16_t event);

/* ------------------------------------------------------------ power manager
 * Target: hal_pwrmgr_lock/unlock() (pwrmgr.h). The collar holds NO lock
 * in steady state so the OSAL power manager can deep-sleep the chip
 * between events; locks are taken only around short critical sections
 * (ADC read, flash write) and released immediately after. */
int hal_pwrmgr_lock_app(void);
int hal_pwrmgr_unlock_app(void);
/* Retain SRAM across deep sleep. Target: hal_pwrmgr_RAM_retention().
 * Pass RET_SRAM0|RET_SRAM1|RET_SRAM2 (pwrmgr.h) to retain all 64 KB. */
int hal_pwrmgr_ram_retention(uint32_t sram_mask);
/* Retain all 64 KB SRAM (RET_SRAM0|RET_SRAM1|RET_SRAM2). */
int hal_pwrmgr_retain_all_sram(void);

/* ------------------------------------------------------------ GAP broadcaster
 * Target: GAPRole_SetParameter() (profiles/Roles/broadcaster.h) and
 * GAP_SetParamValue() (ble/include/gap.h).
 * hal_adv_set_payload(): set the 21-byte advert (GAPROLE_ADVERT_DATA).
 * hal_adv_enable(): GAPROLE_ADVERT_ENABLED (0 = off, 1 = on).
 * hal_adv_set_interval_ms(): advertising interval. There is NO interval
 *   parameter on the broadcaster role itself — the interval comes from
 *   the GAP parameters TGAP_GEN_DISC_ADV_INT_MIN/MAX (and the limited-
 *   discoverable pair). This wrapper sets BOTH pairs to the same value
 *   (units of 0.625 ms; 10000 ms -> 16000 units, the uint16 max is
 *   16384 = 10.24 s, so 10 s fits). UNVERIFIED which pair the
 *   broadcaster path actually uses — measure the real interval on the
 *   bench (T2/T8) and delete the unused pair (docs/SDK_NOTES.md). */
int hal_adv_set_payload(const uint8_t *adv, uint8_t len);
int hal_adv_enable(uint8_t enable);
int hal_adv_set_interval_ms(uint16_t interval_ms);
/* GAP role lifecycle. hal_gap_init(task_id): GAPRole_Init().
 * hal_gap_start(): GAPRole_StartDevice() with NULL callbacks (the
 * broadcaster checks pfnStateChange for NULL before calling it —
 * broadcaster.c, verified). hal_gap_set_adv_type_nonconn():
 * GAPROLE_ADV_EVENT_TYPE = GAP_ADTYPE_ADV_NONCONN_IND (the role's
 * default is already NONCONN_IND; this sets it explicitly).
 * hal_gap_set_off_time_ms(0): GAPROLE_ADVERT_OFF_TIME = 0, i.e.
 * advertise continuously at the interval instead of in 30 s bursts
 * (broadcaster.c: off-time 0 = "should not stop advertising"). */
int hal_gap_init(uint8_t task_id);
int hal_gap_start(void);
int hal_gap_set_adv_type_nonconn(void);
int hal_gap_set_off_time_ms(uint16_t off_ms);
/* Advert-end notification (fix round v4.5-fw-1, A8 / guard B7):
 * LL_EXT_AdvEventNotice() (SDK components/ble/controller/ll.h)
 * posts `event` to `task_id` whenever an advert finishes. A
 * non-zero event enables the notice, zero disables it. The app
 * uses it to stamp the REAL end-of-TX time for the guard's 150 ms
 * drop — the fw-3 claim that "no controller adv-end callback
 * exists" was WRONG (the LL-level API exists; only the GAP-role
 * callback table has none). Returns 0 on LL_STATUS_SUCCESS, -2
 * otherwise. If it fails, the app keeps the old behaviour (the
 * stamp in collar_refresh_adv) — the notice is an accuracy
 * improvement, not a dependency. */
int hal_adv_end_notice_enable(uint8_t task_id, uint16_t event);
/* Drain pending OSAL messages for a task (SYS_EVENT_MSG handling).
 * Target: osal_msg_receive() / osal_msg_deallocate() (OSAL.h). */
void hal_msg_drain(uint8_t task_id);

/* ------------------------------------------------------------ watchdog (fix #4)
 * Target: watchdog_config() / hal_watchdog_feed()
 * (components/driver/watchdog/watchdog.h). WDG_8S, polling mode:
 * on expiry the chip resets. hal_watchdog_start() enables it;
 * hal_watchdog_kick() feeds it. Feed ONLY from the FIFO drain
 * path (after a successful drain) — never from the 10 s tick.
 * Enable ONLY after the start delay (fix #5). */
void hal_watchdog_start(void);
void hal_watchdog_kick(void);
/* Bluetooth device address (fix #5): GAPROLE_BD_ADDR, 6 bytes,
 * read from the controller. 0 on success, -1/-2 on failure. */
int hal_get_bd_addr(uint8_t addr[6]);

/* ------------------------------------------------------------ persistence
 * Target: osal_snv_read/write() (osal/include/osal_snv.h).
 * SNV ID 0x80 is the collar's own (flash_store.h). VERIFIED SAFE in
 * fix round v4.4-fw-3 (audit #6): SDK bcomdef.h:175-190 documents
 * every BLE stack NV range (IRK 0x02, CSRK 0x03, SIGNCOUNTER 0x04,
 * GAP Bond 0x20-0x5f, GATT config 0x70-0x79) and 0x80 is above them
 * all; the only other SNV users in the SDK (gapbondmgr.c, central.c)
 * use those ranges (central.c's calls are commented out), and
 * osal_snv.c has no ID range checks. No customer range is
 * documented in this SDK. See docs/SDK_NOTES.md. Returns 0 on
 * success, <0 on error. */
int hal_snv_read(uint8_t id, uint8_t len, void *buf);
int hal_snv_write(uint8_t id, uint8_t len, const void *buf);
/* Flash free space (fix round v4.4-fw-3, audit #2): wraps
 * hal_fs_get_free_size() (fs.h:214). The app queries it BEFORE
 * every save and defers the save when free < record_len + 32
 * (the inline-GC trigger in osal_snv.c:108-118). Returns 0 on
 * success (and fills *free_size_out), <0 on error. */
int hal_fs_free_size(uint32_t *free_size_out);

/* Raw flash (SDK flash.h: hal_flash_read/write/erase_sector).
 * DELETED (review B13): the names duplicate the SDK's own
 * hal_flash_* (flash.h), so the Keil link fails with duplicate
 * symbols (L6200E). They were unused — flash_store.c uses SNV, not
 * raw flash. There is NO linker-reserved flash region defined for
 * collar data; do NOT re-add raw-flash access without first
 * reserving a region outside the code and SNV areas. */

#endif /* HAL_PHY6252_H */
