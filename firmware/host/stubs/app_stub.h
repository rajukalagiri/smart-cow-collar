/* app_stub.h — test control + recording accessors for app_stub.c. */
#ifndef APP_STUB_H
#define APP_STUB_H

#include <stdint.h>

void app_stub_reset(void);
void app_stub_set_vbat_pin_mv(int32_t mv);
void app_stub_set_vbat_fail(int fail);
void app_stub_set_bd_addr(const uint8_t addr[6]);
/* Factory-UART test feed/capture (fw-4): feed ASCII lines for the
 * app to read on COLLAR_EVT_CAL_RX; read back everything the app
 * has sent on the UART. */
void app_stub_uart_feed(const char *s);
const char *app_stub_uart_sent(void);
void app_stub_uart_sent_clear(void);

int app_stub_adv_enabled(void);
const uint8_t *app_stub_adv_payload(void);
uint8_t app_stub_adv_payload_len(void);
int app_stub_clock_init_called(void);
int app_stub_wdt_started(void);
uint32_t app_stub_wdt_kicks(void);
int app_stub_uart_on(void);
int app_stub_uart_deinit_called(void);
int app_stub_adv_end_notice_called(void);  /* A8: notice enabled */
uint16_t app_stub_last_timer_event(void);
uint32_t app_stub_last_timer_ms(void);
int app_stub_irq_count(void);
int app_stub_irq_find(uint8_t p_number, uint8_t rising, uint16_t event);

#endif /* APP_STUB_H */
