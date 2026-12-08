/* hal_gpio_fast.c — GPIO-only HAL (see hal_gpio_fast.h).
 *
 * Register model (SDK gpio.c): the gpio_pin_e value IS the AP_GPIO bit
 * (BIT(pin)); direction lives in AP_GPIO->swporta_ddr, output level in
 * AP_GPIO->swporta_dr, input level in AP_GPIO->ext_porta. The SDK's
 * hal_gpio_pin_init() refuses INPUT on a pin already assigned OUTPUT
 * (gpio.c:238, PPlus_ERR_INVALID_STATE) — so direction is set ONCE
 * here, at init, and toggled afterwards only by direct DDR writes.
 * Never call hal_gpio_pin_init() on SCL/SDA after init.
 */
#include "hal_gpio_fast.h"

/* SCL = P11 (enum 7), SDA = P14 (enum 8). Resolved once, at init. */
static gpio_pin_e s_scl = GPIO_DUMMY;
static gpio_pin_e s_sda = GPIO_DUMMY;

/* Direct DDR/DR writes — the same registers hal_gpio_fast_write()
 * (gpio.c:175-184) and hal_gpio_pin_init() (gpio.c:252-257) use. */
static void ddr_set(gpio_pin_e p)   { AP_GPIO->swporta_ddr |= BIT(p); }
static void ddr_clear(gpio_pin_e p) { AP_GPIO->swporta_ddr &= ~BIT(p); }
static void dr_clear(gpio_pin_e p)  { AP_GPIO->swporta_dr &= ~BIT(p); }

int hal_i2c_fast_init(void)
{
    s_scl = collar_gpio_pin(PIN_I2C_SCL);
    s_sda = collar_gpio_pin(PIN_I2C_SDA);
    if (s_scl == GPIO_DUMMY || s_sda == GPIO_DUMMY) return -1;
    /* Direction set ONCE via the SDK (maintains pin_assignments);
     * DR = 0 so the first "low" needs no extra write. */
    (void)hal_gpio_pin_init(s_scl, GPIO_OUTPUT);
    (void)hal_gpio_pin_init(s_sda, GPIO_OUTPUT);
    dr_clear(s_scl);
    dr_clear(s_sda);
    /* Release both lines (input, floating — R2/R3 pull high) and
     * check the bus is idle. */
    hal_i2c_scl_release();
    hal_i2c_sda_release();
    hal_delay_us(10);
    if (!hal_gpio_read(s_scl) || !hal_gpio_read(s_sda)) return -1;
    return 0;
}

void hal_i2c_fast_reinit(void)
{
    /* Re-assert DDR after a possible sleep reset. DR stays 0 (low
     * level) — the lines are released by clearing DDR, not by DR. */
    if (s_scl != GPIO_DUMMY && s_sda != GPIO_DUMMY) {
        ddr_clear(s_scl);
        ddr_clear(s_sda);
    }
}

void hal_i2c_scl_low(void)     { ddr_set(s_scl); /* DR already 0 */ }
void hal_i2c_scl_release(void) { ddr_clear(s_scl); }
void hal_i2c_sda_low(void)     { ddr_set(s_sda); /* DR already 0 */ }
void hal_i2c_sda_release(void) { ddr_clear(s_sda); }

/* ---- VBAT divider enable (P31) — fix round v4.4-fw-3, audit #1 ----
 * P31 = GPIO_P31 (enum 19). Direction is set ONCE in hal_vbat_en_init()
 * via the SDK (maintains pin_assignments); afterwards only direct DDR
 * writes toggle it — NEVER hal_gpio_pin_init(INPUT) on this pin, which
 * the SDK refuses (gpio.c:238) and which left P31 stuck LOW (1.8 uA)
 * in v4.4-fw-2. DR is kept 0, so "low" needs only a DDR set and
 * "idle" only a DDR clear. A deep-sleep GPIO-block reset cannot wedge
 * this: every sample re-asserts the direction in hal_vbat_en_low(). */
void hal_vbat_en_init(void)
{
    gpio_pin_e p = collar_gpio_pin(PIN_VBAT_EN);
    (void)hal_gpio_pin_init(p, GPIO_OUTPUT);
    dr_clear(p);  /* DR = 0: the first "low" needs no extra write */
    ddr_clear(p); /* idle (high-Z) until the first sample */
}

void hal_vbat_en_low(void)
{
    /* Drive P31 LOW: DDR set, DR already 0. */
    ddr_set(collar_gpio_pin(PIN_VBAT_EN));
}

void hal_vbat_en_idle(void)
{
    /* High-Z idle: DDR clear (input, floating). DR stays 0 — the pin
     * is an input, so DR is irrelevant; do NOT write DR here. */
    ddr_clear(collar_gpio_pin(PIN_VBAT_EN));
}

/* ---- factory-UART park-down (P9/P10) — fix round v4.4-fw-3, N4 ----
 * After the UART is de-inited, P9 (TX) was an output under the UART
 * driver, so pin_init(INPUT) would hit the same gpio.c:238 refusal
 * as P31. Park both pins with direct DDR writes + pull-downs instead.
 * P10 (RX) was an input already; clearing its DDR again is harmless
 * and keeps the two pins symmetric. */
void hal_uart_pins_park(void)
{
    gpio_pin_e tx = collar_gpio_pin(PIN_UART_TX);
    gpio_pin_e rx = collar_gpio_pin(PIN_UART_RX);
    ddr_clear(tx);
    ddr_clear(rx);
    hal_gpio_pull_set(tx, GPIO_PULL_DOWN);
    hal_gpio_pull_set(rx, GPIO_PULL_DOWN);
}

/* ---- LED ---- */
void hal_led_init(void)
{
    gpio_pin_e p = collar_gpio_pin(PIN_LED);
    (void)hal_gpio_pin_init(p, GPIO_OUTPUT);
    hal_led_off();
    /* Hold the OFF level across deep sleep (review B2). */
    (void)hal_gpioretention_register(p);
}

void hal_led_on(void)
{
    /* ACTIVE-LOW: P18 LOW lights D1 (netlist-verified, review B2). */
    hal_gpio_fast_write(collar_gpio_pin(PIN_LED), 0);
}

void hal_led_off(void)
{
    /* ACTIVE-LOW: P18 HIGH turns D1 off (both ends at VDD, 0 V
     * across the LED, ~0 current). NOT hal_gpio_write() — that
     * re-runs hal_gpio_pin_init() on every call (review a9). */
    hal_gpio_fast_write(collar_gpio_pin(PIN_LED), 1);
}

/* ---- unused GPIOs ---- */
void hal_gpio_unused_pulldowns(void)
{
    /* Bonded-out but unconnected on the v4.4 netlist (U1 pinfunctions
     * show no P1/P25/P26/P27 — not bonded out on the PB-03F module).
     * Input + pull-down, so nothing floats. P16/P17 are the crystal
     * pins (leave in reset state); P2/P3 are SWD; P9/P10 are UART0. */
    static const gpio_pin_e unused[] = { P0, P15, P20, P33 };
    for (uint8_t i = 0; i < (uint8_t)(sizeof(unused) / sizeof(unused[0]));
         i++) {
        (void)hal_gpio_pin_init(unused[i], GPIO_INPUT);
        hal_gpio_pull_set(unused[i], GPIO_PULL_DOWN);
    }
#if !COLLAR_TAMPER_FITTED
    /* P32 tamper loop is DNP in the Cheapest build — unconnected. */
    (void)hal_gpio_pin_init(P32, GPIO_INPUT);
    hal_gpio_pull_set(P32, GPIO_PULL_DOWN);
#endif
#if !COLLAR_VARIANT_SAFER
    /* P34 SUP_OUT exists only in the Safer build (U6 fitted). */
    (void)hal_gpio_pin_init(P34, GPIO_INPUT);
    hal_gpio_pull_set(P34, GPIO_PULL_DOWN);
#endif
}
