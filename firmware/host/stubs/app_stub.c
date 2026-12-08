/* app_stub.c — host stubs for the target-only HAL functions that
 * app_main.c calls, for host/test_app_main.c ONLY.
 *
 * Functions already provided elsewhere are NOT redefined here:
 *   hal_stub.c: hal_now_ms, hal_delay_us, hal_gpio_*, hal_snv_*,
 *     hal_fs_get_free_size (FS free-space model).
 *   hal_gpio_fast.c (real): hal_led_*, hal_gpio_unused_pulldowns,
 *     hal_vbat_en_init/low/idle, hal_uart_pins_park.
 * Everything else app_main.c needs from hal_phy6252.h is stubbed
 * here with scriptable behaviour + call recording, so the test can
 * drive collar_Init / collar_ProcessEvent end to end on the host.
 */
#include <stdint.h>
#include <string.h>
#include "hal_phy6252.h"
#include "hal_gpio_fast.h"  /* hal_uart_pins_park (real, A5 stub fix) */
#include "hal_stub.h"
#include "payload.h"  /* PAYLOAD_ADV_DATA_LEN (advert buffer size) */
#include "fs.h"  /* hal_fs_get_free_size (stub SDK header) */

/* ---- scripted inputs ---- */
static int32_t s_vbat_pin_mv = 1800;  /* pin mV; x2 divider = 3600 mV */
static int s_vbat_fail = 0;
static uint8_t s_bd_addr[6] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06 };

void app_stub_set_vbat_pin_mv(int32_t mv) { s_vbat_pin_mv = mv; }
void app_stub_set_vbat_fail(int fail) { s_vbat_fail = fail; }
void app_stub_set_bd_addr(const uint8_t addr[6])
{
    memcpy(s_bd_addr, addr, 6);
}

/* ---- recorded outputs ---- */
static uint8_t s_adv_payload[PAYLOAD_ADV_DATA_LEN];
static uint8_t s_adv_payload_len = 0;
static uint8_t s_adv_enabled = 0;
static uint8_t s_clock_init_called = 0;
static uint8_t s_wdt_started = 0;
static uint32_t s_wdt_kicks = 0;
static uint8_t s_uart_on = 0;
static uint8_t s_uart_deinit_called = 0;
static uint8_t s_adv_end_notice_called = 0;  /* A8: notice enabled */
static uint16_t s_last_timer_event = 0;
static uint32_t s_last_timer_ms = 0;
/* Factory-UART test feed/capture (fw-4): bytes the test feeds are
 * returned by hal_factory_uart_read; bytes the app sends are
 * appended to s_uart_sent (NUL-terminated for strstr checks). */
#define APP_STUB_UART_BUF 512
static uint8_t s_uart_in[APP_STUB_UART_BUF];
static uint16_t s_uart_in_head = 0, s_uart_in_tail = 0;
static char s_uart_sent[APP_STUB_UART_BUF];
static uint16_t s_uart_sent_len = 0;

void app_stub_uart_feed(const char *s)
{
    while (s != NULL && *s != '\0') {
        s_uart_in[s_uart_in_tail] = (uint8_t)*s;
        s_uart_in_tail = (uint16_t)((s_uart_in_tail + 1) % APP_STUB_UART_BUF);
        s++;
    }
}

const char *app_stub_uart_sent(void) { return s_uart_sent; }

void app_stub_uart_sent_clear(void)
{
    s_uart_sent_len = 0;
    s_uart_sent[0] = '\0';
}

int app_stub_adv_enabled(void) { return s_adv_enabled; }
const uint8_t *app_stub_adv_payload(void) { return s_adv_payload; }
uint8_t app_stub_adv_payload_len(void) { return s_adv_payload_len; }
int app_stub_clock_init_called(void) { return s_clock_init_called; }
int app_stub_wdt_started(void) { return s_wdt_started; }
uint32_t app_stub_wdt_kicks(void) { return s_wdt_kicks; }
int app_stub_uart_on(void) { return s_uart_on; }
int app_stub_uart_deinit_called(void) { return s_uart_deinit_called; }
uint16_t app_stub_last_timer_event(void) { return s_last_timer_event; }
uint32_t app_stub_last_timer_ms(void) { return s_last_timer_ms; }

/* IRQ registrations (pin P-number, rising, event). */
#define APP_STUB_IRQ_MAX 8
static uint8_t s_irq_pin[APP_STUB_IRQ_MAX];
static uint8_t s_irq_rising[APP_STUB_IRQ_MAX];
static uint16_t s_irq_event[APP_STUB_IRQ_MAX];
static int s_irq_n = 0;

int app_stub_irq_count(void) { return s_irq_n; }
int app_stub_irq_find(uint8_t p_number, uint8_t rising, uint16_t event)
{
    for (int i = 0; i < s_irq_n; i++)
        if (s_irq_pin[i] == p_number && s_irq_rising[i] == rising
            && s_irq_event[i] == event)
            return 1;
    return 0;
}

void app_stub_reset(void)
{
    s_vbat_pin_mv = 1800;
    s_vbat_fail = 0;
    memset(s_adv_payload, 0, sizeof(s_adv_payload));
    s_adv_payload_len = 0;
    s_adv_enabled = 0;
    s_clock_init_called = 0;
    s_wdt_started = 0;
    s_wdt_kicks = 0;
    s_uart_on = 0;
    s_uart_deinit_called = 0;
    s_adv_end_notice_called = 0;
    s_last_timer_event = 0;
    s_last_timer_ms = 0;
    s_uart_in_head = 0;
    s_uart_in_tail = 0;
    s_uart_sent_len = 0;
    s_uart_sent[0] = '\0';
    s_irq_n = 0;
}

/* ---- HAL stubs (target-only functions in hal_phy6252.c) ---- */
void hal_clock_init_32k(void) { s_clock_init_called = 1; }

int hal_vbat_adc_read_mv(int32_t *mv_out)
{
    if (mv_out == NULL) return -1;
    if (s_vbat_fail) return -3;
    *mv_out = s_vbat_pin_mv;
    return 0;
}

int hal_fs_free_size(uint32_t *free_size_out)
{
    /* Modelled by the stub FS (hal_stub.c): the test scripts it
     * with stub_fs_set_free_size(). */
    if (free_size_out == NULL) return -1;
    return hal_fs_get_free_size(free_size_out) == 0 ? 0 : -2;
}

int hal_pwrmgr_retain_all_sram(void) { return 0; }
int hal_pwrmgr_lock_app(void) { return 0; }
int hal_pwrmgr_unlock_app(void) { return 0; }

int hal_gpio_wakeup_enable(uint8_t p_number, uint8_t rising)
{
    (void)p_number; (void)rising;
    return 0;
}

int hal_gpio_irq_register(uint8_t p_number, uint8_t rising,
                          uint8_t task_id, uint16_t event)
{
    (void)task_id;
    if (s_irq_n < APP_STUB_IRQ_MAX) {
        s_irq_pin[s_irq_n] = p_number;
        s_irq_rising[s_irq_n] = rising ? 1 : 0;
        s_irq_event[s_irq_n] = event;
        s_irq_n++;
    }
    return 0;
}

/* GPIO retention wrappers (hal_phy6252.c on target): delegate to
 * the SDK-named stub functions. */
int hal_gpio_retention_register(uint8_t p_number)
{
    return hal_gpioretention_register(collar_gpio_pin(p_number));
}

int hal_gpio_retention_unregister(uint8_t p_number)
{
    return hal_gpioretention_unregister(collar_gpio_pin(p_number));
}

uint8_t hal_timer_start(uint8_t task_id, uint16_t event,
                        uint32_t timeout_ms)
{
    (void)task_id;
    s_last_timer_event = event;
    s_last_timer_ms = timeout_ms;
    return 0;
}

uint8_t hal_timer_stop(uint8_t task_id, uint16_t event)
{
    (void)task_id; (void)event;
    return 0;
}

uint8_t hal_event_set(uint8_t task_id, uint16_t event)
{
    (void)task_id; (void)event;
    return 0;
}

void hal_msg_drain(uint8_t task_id) { (void)task_id; }

int hal_gap_init(uint8_t task_id) { (void)task_id; return 0; }
int hal_gap_start(void) { return 0; }

/* Advert-end notice (fix round v4.5-fw-1, A8): record that the app
 * enabled it (the test asserts Init enables it). The stub never
 * delivers COLLAR_EVT_ADV_END on its own — the test fires the
 * event directly, which is the model of the controller posting it
 * at the end of an advert. */
int hal_adv_end_notice_enable(uint8_t task_id, uint16_t event)
{
    (void)task_id;
    if (event != 0) s_adv_end_notice_called = 1;
    return 0;
}

int app_stub_adv_end_notice_called(void)
{
    return s_adv_end_notice_called;
}
int hal_gap_set_adv_type_nonconn(void) { return 0; }
int hal_gap_set_off_time_ms(uint16_t off_ms) { (void)off_ms; return 0; }
int hal_adv_set_interval_ms(uint16_t interval_ms)
{
    (void)interval_ms;
    return 0;
}

int hal_adv_set_payload(const uint8_t *adv, uint8_t len)
{
    if (adv == NULL || len > PAYLOAD_ADV_DATA_LEN) return -1;
    memcpy(s_adv_payload, adv, len);
    s_adv_payload_len = len;
    return 0;
}

int hal_adv_enable(uint8_t enable)
{
    s_adv_enabled = enable ? 1 : 0;
    return 0;
}

int hal_get_bd_addr(uint8_t addr[6])
{
    if (addr == NULL) return -1;
    memcpy(addr, s_bd_addr, 6);
    return 0;
}

int hal_factory_uart_init(uint8_t task_id, uint16_t event)
{
    (void)task_id; (void)event;
    s_uart_on = 1;
    /* Model the UART mux taking the pins (target: hal_uart_init()
     * configures P9 as the TX output and P10 as the RX input).
     * This makes the A5 park test meaningful: without it P9 would
     * never be an output in the stub and the DDR check would pass
     * vacuously. First-time configuration — the gpio.c:238 refusal
     * does not apply (neither pin was an output). */
    (void)hal_gpio_pin_init(GPIO_P09, GPIO_OUTPUT);
    (void)hal_gpio_pin_init(GPIO_P10, GPIO_INPUT);
    return 0;
}

int hal_factory_uart_deinit(void)
{
    s_uart_on = 0;
    s_uart_deinit_called = 1;
    /* A5 stub-fidelity fix (fix round v4.5-fw-1): the target
     * hal_factory_uart_deinit() (hal_phy6252.c) calls
     * hal_uart_pins_park() after hal_uart_deinit() — the old stub
     * did not, so the host test could not see the park and the
     * end-to-end CAL_END path was untested. hal_uart_pins_park()
     * is the REAL function (hal_gpio_fast.c): direct-DDR park +
     * pull-downs on P9/P10. */
    hal_uart_pins_park();
    return 0;
}

int hal_factory_uart_send(const uint8_t *buf, uint16_t len)
{
    uint16_t i;
    if (buf == NULL) return -1;
    for (i = 0; i < len && s_uart_sent_len < APP_STUB_UART_BUF - 1; i++) {
        s_uart_sent[s_uart_sent_len++] = (char)buf[i];
    }
    s_uart_sent[s_uart_sent_len] = '\0';
    return 0;
}

uint16_t hal_factory_uart_read(uint8_t *buf, uint16_t len)
{
    uint16_t n = 0;
    if (buf == NULL) return 0;
    while (n < len && s_uart_in_head != s_uart_in_tail) {
        buf[n++] = s_uart_in[s_uart_in_head];
        s_uart_in_head = (uint16_t)((s_uart_in_head + 1) % APP_STUB_UART_BUF);
    }
    return n;
}

void hal_watchdog_start(void) { s_wdt_started = 1; }
void hal_watchdog_kick(void) { s_wdt_kicks++; }
