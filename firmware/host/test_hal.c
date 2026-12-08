/* test_hal.c — hal_gpio_fast.c (I2C fast path, LED, unused pins)
 * against the register-based GPIO stub.
 *
 * Verifies (review B2, a9, fix #8):
 *   - I2C release actually releases: after scl_low() + scl_release()
 *     the line reads HIGH. (The OLD code called hal_gpio_pin_init()
 *     INPUT after OUTPUT, which the SDK REFUSES — gpio.c:238 — so the
 *     line stayed driven LOW and the bus wedged. This test FAILS on
 *     the old code.)
 *   - No hal_gpio_pin_init() during I2C edges (only the 2 at init).
 *   - LED is ACTIVE-LOW: init leaves P18 HIGH (off) with retention
 *     registered; on() drives P18 LOW; off() drives P18 HIGH.
 *   - Unused GPIOs (P0/P15/P20/P33 + P32/P34 in the Cheapest build)
 *     are inputs with pull-down; crystal pins P16/P17 are untouched.
 * Exit 0 on pass, 1 on any failure.
 */
#include <stdio.h>
#include <stdint.h>
#include "hal_gpio_fast.h"
#include "hal_stub.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

int main(void)
{
    /* ---- I2C fast path ---- */
    stub_reset();
    int rc = hal_i2c_fast_init();
    CHECK(rc == 0, "hal_i2c_fast_init rc=%d", rc);
    /* After init both lines are released (DDR 0) and read high. */
    CHECK(stub_gpio_ddr_bit(GPIO_P11) == 0, "SCL DDR released after init");
    CHECK(stub_gpio_ddr_bit(GPIO_P14) == 0, "SDA DDR released after init");
    CHECK(hal_gpio_read(GPIO_P11), "SCL reads high after init");
    CHECK(hal_gpio_read(GPIO_P14), "SDA reads high after init");
    CHECK(stub_pin_init_count() == 2,
          "pin_init calls at init: %d, expected 2", stub_pin_init_count());

    /* Drive low, then release — the release MUST actually release
     * (the old pin_init(INPUT) path was refused by the SDK). */
    hal_i2c_scl_low();
    CHECK(stub_gpio_ddr_bit(GPIO_P11) == 1, "SCL DDR set after low");
    CHECK(!hal_gpio_read(GPIO_P11), "SCL reads low after low");
    hal_i2c_scl_release();
    CHECK(stub_gpio_ddr_bit(GPIO_P11) == 0, "SCL DDR cleared after release");
    CHECK(hal_gpio_read(GPIO_P11),
          "SCL reads HIGH after release (old code stayed LOW)");

    hal_i2c_sda_low();
    CHECK(!hal_gpio_read(GPIO_P14), "SDA reads low after low");
    hal_i2c_sda_release();
    CHECK(stub_gpio_ddr_bit(GPIO_P14) == 0, "SDA DDR cleared after release");
    CHECK(hal_gpio_read(GPIO_P14),
          "SDA reads HIGH after release (old code stayed LOW)");

    /* No pin_init during edges, and reinit() is also pin_init-free. */
    CHECK(stub_pin_init_count() == 2,
          "pin_init calls after edges: %d, expected 2",
          stub_pin_init_count());
    hal_i2c_fast_reinit();
    CHECK(stub_pin_init_count() == 2, "pin_init calls after reinit: %d",
          stub_pin_init_count());
    CHECK(hal_gpio_read(GPIO_P11) && hal_gpio_read(GPIO_P14),
          "bus idle after reinit");

    /* ---- LED (active-low, review B2) ---- */
    stub_reset();
    hal_led_init();
    CHECK(stub_gpio_ddr_bit(GPIO_P18) == 1, "LED P18 is output after init");
    CHECK(stub_gpio_dr_bit(GPIO_P18) == 1,
          "LED P18 HIGH after init (off, active-low)");
    CHECK(stub_pin_retained(GPIO_P18) == 1,
          "LED P18 registered for GPIO retention");
    hal_led_on();
    CHECK(stub_gpio_dr_bit(GPIO_P18) == 0,
          "LED P18 LOW after on() (active-low)");
    hal_led_off();
    CHECK(stub_gpio_dr_bit(GPIO_P18) == 1,
          "LED P18 HIGH after off() (active-low)");
    CHECK(stub_pin_init_count() == 1,
          "pin_init calls for LED: %d, expected 1 (init only)",
          stub_pin_init_count());

    /* ---- unused GPIOs ---- */
    stub_reset();
    hal_gpio_unused_pulldowns();
    static const gpio_pin_e unused[] = { P0, P15, P20, P33, P32, P34 };
    for (unsigned i = 0; i < sizeof(unused) / sizeof(unused[0]); i++) {
        gpio_pin_e p = unused[i];
        CHECK(stub_gpio_ddr_bit(p) == 0,
              "unused pin %d is input (DDR 0)", (int)p);
        CHECK(stub_pin_pull(p) == GPIO_PULL_DOWN,
              "unused pin %d has pull-down (got %d)", (int)p,
              stub_pin_pull(p));
    }
    /* Crystal pins untouched (left in reset state, bench check T2). */
    CHECK(stub_pin_pull(P16) == GPIO_FLOATING,
          "P16 crystal pin untouched (pull %d)", stub_pin_pull(P16));
    CHECK(stub_pin_pull(P17) == GPIO_FLOATING,
          "P17 crystal pin untouched (pull %d)", stub_pin_pull(P17));
    /* SWD + UART pins untouched. */
    CHECK(stub_pin_pull(P2) == GPIO_FLOATING, "P2 SWD untouched");
    CHECK(stub_pin_pull(P3) == GPIO_FLOATING, "P3 SWD untouched");
    CHECK(stub_pin_pull(P9) == GPIO_FLOATING, "P9 UART untouched");
    CHECK(stub_pin_pull(P10) == GPIO_FLOATING, "P10 UART untouched");

    /* ---- P31 VBAT_EN (fix round v4.4-fw-3, audit #1) ---- */
    stub_reset();
    /* FAIL-ON-OLD-CODE DEMONSTRATION: the old path switched P31
     * OUTPUT->INPUT with hal_gpio_pin_init(). The stub models the
     * SDK refusal (gpio.c:238): pin_init(INPUT) on an OUTPUT pin
     * returns -1 and leaves DDR unchanged. Run the OLD sequence
     * and assert it FAILS to release — this is the behaviour the
     * new code must not have. */
    {
        int rc_old;
        (void)hal_gpio_pin_init(GPIO_P31, GPIO_OUTPUT);
        hal_gpio_write(GPIO_P31, 0);  /* drive LOW (as the old en_low did) */
        CHECK(stub_gpio_ddr_bit(GPIO_P31) == 1, "old path: P31 driven LOW");
        rc_old = hal_gpio_pin_init(GPIO_P31, GPIO_INPUT);
        CHECK(rc_old != 0,
              "old path: pin_init(INPUT) on OUTPUT P31 is refused (rc=%d)",
              rc_old);
        CHECK(stub_gpio_ddr_bit(GPIO_P31) == 1,
              "old path: P31 DDR STAYS 1 after the refused pin_init "
              "(stuck LOW, 1.8 uA — the audit #1 bug)");
    }
    /* NEW path: init once, then low()/idle() via direct DDR only. */
    stub_reset();
    hal_vbat_en_init();
    CHECK(stub_gpio_ddr_bit(GPIO_P31) == 0,
          "P31 idle (high-Z) after init");
    CHECK(stub_pin_init_count() == 1,
          "P31 init: exactly 1 pin_init call (got %d)",
          stub_pin_init_count());
    hal_vbat_en_low();
    CHECK(stub_gpio_ddr_bit(GPIO_P31) == 1, "P31 DDR set after en_low");
    CHECK(stub_gpio_dr_bit(GPIO_P31) == 0, "P31 DR 0 after en_low");
    CHECK(!hal_gpio_read(GPIO_P31), "P31 reads LOW after en_low");
    hal_vbat_en_idle();
    CHECK(stub_gpio_ddr_bit(GPIO_P31) == 0,
          "P31 DDR cleared after en_idle (high-Z)");
    CHECK(hal_gpio_read(GPIO_P31),
          "P31 reads HIGH after en_idle (released)");
    /* Repeated low/idle cycles: no pin_init after init, DDR follows. */
    for (int i = 0; i < 3; i++) {
        hal_vbat_en_low();
        CHECK(stub_gpio_ddr_bit(GPIO_P31) == 1, "P31 DDR set, cycle %d", i);
        hal_vbat_en_idle();
        CHECK(stub_gpio_ddr_bit(GPIO_P31) == 0,
              "P31 DDR cleared, cycle %d", i);
    }
    CHECK(stub_pin_init_count() == 1,
          "P31: still 1 pin_init after 3 low/idle cycles (got %d)",
          stub_pin_init_count());

    /* ---- UART park-down (fix round v4.4-fw-3, N4) ---- */
    stub_reset();
    /* P9 (TX) as an output under the UART, P10 (RX) as input — then
     * park: both must end input with pull-down, via direct DDR
     * (pin_init(INPUT) on the TX output would hit the same refusal
     * as P31 — demonstrate it, then the new path). */
    (void)hal_gpio_pin_init(GPIO_P09, GPIO_OUTPUT);
    (void)hal_gpio_pin_init(GPIO_P10, GPIO_INPUT);
    CHECK(hal_gpio_pin_init(GPIO_P09, GPIO_INPUT) != 0,
          "old path: pin_init(INPUT) on OUTPUT P9 is refused too");
    CHECK(stub_gpio_ddr_bit(GPIO_P09) == 1,
          "old path: P9 DDR stays 1 after the refused pin_init");
    hal_uart_pins_park();
    CHECK(stub_gpio_ddr_bit(GPIO_P09) == 0, "P9 DDR cleared by park");
    CHECK(stub_gpio_ddr_bit(GPIO_P10) == 0, "P10 DDR cleared by park");
    CHECK(stub_pin_pull(GPIO_P09) == GPIO_PULL_DOWN,
          "P9 pull-down after park (got %d)", stub_pin_pull(GPIO_P09));
    CHECK(stub_pin_pull(GPIO_P10) == GPIO_PULL_DOWN,
          "P10 pull-down after park (got %d)", stub_pin_pull(GPIO_P10));

    if (failures == 0) printf("RESULT: PASS — hal_gpio_fast\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
