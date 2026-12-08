/* hal_gpio_fast.h — GPIO-only HAL: bit-bang I2C fast path, LED, and
 * unused-pin pull-downs.
 *
 * Why this file exists (review a9, B2, B8): the SDK's hal_gpio_pin_init()
 * is NOT a free direction toggle — it returns PPlus_ERR_INVALID_STATE
 * when asked for INPUT on a pin already assigned OUTPUT (gpio.c:238),
 * so the old i2c_bb.c "release" (pin_init(INPUT) after pin_init(OUTPUT))
 * silently FAILED on real hardware: SCL/SDA stayed driven LOW after
 * the first low and the bus wedged. The fix is to set direction once
 * at init and toggle it with direct AP_GPIO register writes
 * (swporta_ddr / swporta_dr) — the same registers the SDK itself uses
 * (gpio.c:168-183, BIT(pin) with the gpio_pin_e value as the bit).
 * Reads use hal_gpio_read() (ext_porta when input) — already fast.
 *
 * This file touches ONLY gpio.h (which pulls in AP_GPIO via bus_dev.h
 * -> mcu_phy_bumbee.h on the target) and collar.h, so it compiles on
 * the target (Keil) AND on the host (stub gpio.h provides a fake
 * AP_GPIO with the same register layout). It does NOT call any other
 * SDK API. hal_phy6252.c stays the only file calling the stack/OSAL/
 * ADC/UART SDK APIs.
 *
 * Sleep note: the SDK sleep handler does not touch DDR, but a deep-
 * sleep wake can reset the GPIO block — so every I2C transaction
 * re-asserts the DDR state at START (hal_i2c_fast_reinit(), 2 register
 * writes), never assuming it survived sleep.
 */
#ifndef HAL_GPIO_FAST_H
#define HAL_GPIO_FAST_H

#include <stdint.h>
#include "collar.h"
#include "hal_phy6252.h"  /* collar_gpio_pin(), gpio_pin_e (gpio.h) */

#ifdef __cplusplus
extern "C" {
#endif

/* ---- bit-bang I2C fast path (fix #8) ---- */
/* Set SCL/SDA direction once (OUTPUT via hal_gpio_pin_init, which also
 * maintains the SDK's pin_assignments context), drive both lines
 * released, and check the bus is idle (both high). Returns 0 or <0.
 * Call once at boot, before the first I2C transaction. */
int hal_i2c_fast_init(void);
/* Re-assert the DDR state at the start of a transaction (after a
 * possible sleep reset). Cheap: 2 register writes. */
void hal_i2c_fast_reinit(void);
void hal_i2c_scl_low(void);
void hal_i2c_scl_release(void);   /* input, floating; R2 pulls high */
void hal_i2c_sda_low(void);
void hal_i2c_sda_release(void);   /* input, floating; R3 pulls high */

/* ---- LED (fix #2) ---- */
/* P18 drives D1+R4, ACTIVE-LOW (netlist-verified, review B2): P18 LOW
 * lights the LED, P18 HIGH turns it off. hal_led_init() configures
 * P18 as output, turns the LED off, and registers P18 for GPIO
 * retention so the OFF level is held across deep sleep. */
void hal_led_init(void);
void hal_led_on(void);
void hal_led_off(void);

/* ---- VBAT divider enable (P31) — fix round v4.4-fw-3, audit #1 ----
 * P31 drives the VBAT divider (R13/R14). The old hal_phy6252.c
 * implementation switched P31 OUTPUT->INPUT with hal_gpio_pin_init(),
 * which the SDK REFUSES (gpio.c:238, PPlus_ERR_INVALID_STATE) — P31
 * stayed driven LOW forever, drawing 1.8 uA through the divider.
 * These functions use the SAME direct-DDR method as the I2C path
 * above (direction set once at init via the SDK, toggled afterwards
 * only by DDR writes). hal_vbat_en_init() must be called once at
 * boot (app_main collar_Init does it, before the first sample).
 * hal_vbat_en_low()  : drive P31 LOW (sample the divider).
 * hal_vbat_en_idle() : P31 high-Z input, floating (idle; a stuck-LOW
 *                      P31 draws 1.8 uA through R13/R14).
 * The declarations live in hal_phy6252.h (the app-facing HAL); the
 * implementations live HERE, in the GPIO-only file, so host tests
 * can exercise them against the register stub. */
void hal_vbat_en_init(void);
void hal_vbat_en_low(void);
void hal_vbat_en_idle(void);

/* ---- factory-UART park-down (P9/P10) — fix round v4.4-fw-3, N4 ----
 * After hal_factory_uart_deinit(), P9 (TX, an output under the UART)
 * and P10 (RX) are parked as inputs with pull-downs, using the same
 * direct-DDR method (pin_init(INPUT) on the TX output would hit the
 * same gpio.c:238 refusal as P31 did). Called from
 * hal_factory_uart_deinit() in hal_phy6252.c. */
void hal_uart_pins_park(void);

/* ---- unused GPIOs (fix #8) ---- */
/* Configure every unused GPIO as input with pull-down, so no pin
 * floats (floating inputs cost leakage and can false-trigger the
 * wake logic). P0, P15, P20, P33, and P32/P34 when not fitted.
 * EXCLUDED: P16/P17 (crystal pins — leave in reset state, bench
 * check in T2), P2/P3 (SWD), P9/P10 (UART0 factory-cal port). */
void hal_gpio_unused_pulldowns(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_GPIO_FAST_H */
