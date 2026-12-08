/* STUB uart.h — host-build stand-in for the SDK's
 * components/driver/uart/uart.h. Only the declarations the collar
 * HAL uses (factory-cal UART0 path, fix #7). Values mirror the real
 * header; the host build never calls these (syntax-check only).
 */
#ifndef __STUB_UART_H__
#define __STUB_UART_H__

#include <stdint.h>
#include <stdbool.h>
#include "gpio.h"

typedef enum {
    UART0 = 0,
    UART1 = 1,
} UART_INDEX_e;

typedef enum {
    UART_EVT_TYPE_RX_DATA = 1,
    UART_EVT_TYPE_RX_DATA_TO,
    UART_EVT_TYPE_TX_COMPLETED,
} uart_Evt_Type_t;

typedef struct _uart_Evt_t {
    uint8_t  type;
    uint8_t *data;
    uint8_t  len;
} uart_Evt_t;

typedef void (*uart_Hdl_t)(uart_Evt_t *pev);

typedef struct _uart_Cfg_t {
    gpio_pin_e  tx_pin;
    gpio_pin_e  rx_pin;
    gpio_pin_e  rts_pin;
    gpio_pin_e  cts_pin;
    uint32_t    baudrate;
    bool        use_fifo;
    bool        hw_fwctrl;
    bool        use_tx_buf;
    bool        parity;
    uart_Hdl_t  evt_handler;
} uart_Cfg_t;

int hal_uart_init(uart_Cfg_t cfg, UART_INDEX_e uart_index);
int hal_uart_deinit(UART_INDEX_e uart_index);
int hal_uart_send_buff(UART_INDEX_e uart_index, uint8_t *buff, uint16_t len);

#endif /* __STUB_UART_H__ */
