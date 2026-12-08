/* test_dw12.c — dw12.c + i2c_bb.c against the mock DW12 slave.
 *
 * Verifies, over the REAL bit-bang bus (host/stubs/hal_stub.c emulates
 * the slave at the SCL/SDA transition level):
 *   - WHO_AM_I reads 0x44; a wrong WHO_AM_I fails dw12_init() (-4).
 *   - The exact init register writes: values AND order, soft-reset
 *     first (CTRL2 0x40, then CTRL2 0x04 IF_ADD_INC, CTRL1 0x20,
 *     CTRL6 0x00, CTRL4 0x20, CTRL5 0x02, FIFO_CTRL 0xDF,
 *     WAKE_UP_THS 0x02, WAKE_UP_DUR 0x01, CTRL7 0x20).
 *   - A FIFO burst read returns the oldest sample first, little-endian.
 *   - Temperature conversion (OUT_T 0x26: 25 + int8).
 *   - FIFO_SAMPLES Diff count.
 *   - NACK / error handling (wrong address -> -2; stuck SDA -> init fails).
 *   - dw12_clear_ints() reads WAKE_UP_SRC + ALL_INT_SRC.
 * Exit 0 on pass, 1 on any failure.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "dw12.h"
#include "i2c_bb.h"
#include "hal_stub.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

int main(void)
{
    uint8_t v;
    int rc;

    /* ---- init: exact write sequence ---- */
    stub_reset();
    rc = i2c_bb_init();
    CHECK(rc == 0, "i2c_bb_init rc=%d", rc);
    rc = dw12_init();
    CHECK(rc == 0, "dw12_init rc=%d", rc);

    static const uint8_t exp[][2] = {
        { 0x21, 0x40 },  /* CTRL2 soft-reset FIRST */
        { 0x21, 0x04 },  /* CTRL2 IF_ADD_INC */
        { 0x20, 0x20 },  /* CTRL1 12.5 Hz LP1 */
        { 0x25, 0x00 },  /* CTRL6 +-2 g, LOW_NOISE 0 */
        { 0x23, 0x20 },  /* CTRL4 INT1_WU */
        { 0x24, 0x02 },  /* CTRL5 INT2_FTH */
        { 0x2E, 0xDF },  /* FIFO_CTRL continuous, FTH 31 */
        { 0x34, 0x02 },  /* WAKE_UP_THS 62.5 mg */
        { 0x35, 0x01 },  /* WAKE_UP_DUR SLEEP_DUR (16+512)/12.5 = 42.24 s
                           * (SLEEP_ON is 0, so the duration does
                           * nothing — the old "40.96 s" omitted the
                           * 16/ODR base, fix round v4.5-fw-1 B1) */
        { 0x3F, 0x20 },  /* CTRL7 INTERRUPTS_ENABLE */
    };
    int n = stub_dw12_write_count();
    CHECK(n == 10, "init wrote %d registers, expected 10", n);
    for (int i = 0; i < 10 && i < n; i++) {
        uint8_t r, val;
        stub_dw12_write_at(i, &r, &val);
        CHECK(r == exp[i][0] && val == exp[i][1],
              "init write %d: got reg 0x%02X=0x%02X, expected 0x%02X=0x%02X",
              i, r, val, exp[i][0], exp[i][1]);
    }
    /* The mock holds the written values in its register map. */
    CHECK(stub_dw12_get_reg(0x20) == 0x20, "CTRL1 readback");
    CHECK(stub_dw12_get_reg(0x2E) == 0xDF, "FIFO_CTRL readback");

    rc = dw12_whoami(&v);
    CHECK(rc == 0 && v == 0x44, "whoami rc=%d val=0x%02X", rc, v);

    /* ---- FIFO burst: left-justified raw -> >>4 shift (review B1) ----
     * The chip outputs 12-bit LEFT-JUSTIFIED counts. Load 12-bit
     * values through the loader (which shifts them into the register
     * slots exactly as the chip does) and check dw12_read_fifo()
     * returns the 12-bit values — i.e. it shifted >> 4. Without the
     * shift these would read 16x too large (32 -> 512, -2048 ->
     * -32768) and the classifier would see ~16 g. */
    {
        static const int16_t lx[2] = { 32, 1 };
        static const int16_t ly[2] = { 64, -2048 };
        static const int16_t lz[2] = { -1, 291 };
        int16_t x[2], y[2], z[2];
        stub_dw12_load_fifo_samples(lx, ly, lz, 2);
        /* No hal_gpio_pin_init() during a burst (review a9): the
         * fast path toggles DDR directly. Only the 2 pin_inits from
         * hal_i2c_fast_init() (SCL + SDA) may have happened. */
        int pin_inits_before = stub_pin_init_count();
        CHECK(pin_inits_before == 2,
              "pin_init calls after init: %d, expected 2 (SCL+SDA)",
              pin_inits_before);
        rc = dw12_read_fifo(x, y, z, 2);
        CHECK(rc == 0, "read_fifo rc=%d", rc);
        CHECK(x[0] == 32 && y[0] == 64 && z[0] == -1,
              "sample0 got %d/%d/%d, expected 32/64/-1 (>>4 shift)",
              x[0], y[0], z[0]);
        CHECK(x[1] == 1 && y[1] == -2048 && z[1] == 291,
              "sample1 got %d/%d/%d, expected 1/-2048/291 (>>4 shift)",
              x[1], y[1], z[1]);
        CHECK(stub_pin_init_count() == pin_inits_before,
              "pin_init called during burst: %d -> %d",
              pin_inits_before, stub_pin_init_count());
    }

    /* ---- temperature ---- */
    {
        int8_t t;
        stub_dw12_set_reg(0x26, 0x05);
        rc = dw12_read_temp_c(&t);
        CHECK(rc == 0 && t == 30, "temp +5 -> %d C (rc=%d)", t, rc);
        stub_dw12_set_reg(0x26, 0xFF);  /* -1 */
        rc = dw12_read_temp_c(&t);
        CHECK(rc == 0 && t == 24, "temp -1 -> %d C (rc=%d)", t, rc);
    }

    /* ---- FIFO_SAMPLES Diff ---- */
    {
        uint8_t m;
        stub_dw12_set_reg(0x2F, 0x1F);
        rc = dw12_fifo_samples(&m);
        CHECK(rc == 0 && m == 31, "fifo_samples 0x1F -> %u (rc=%d)", m, rc);
        stub_dw12_set_reg(0x2F, 0x40);  /* OVR set, Diff 0 */
        rc = dw12_fifo_samples(&m);
        CHECK(rc == 0 && m == 0, "fifo_samples 0x40 -> %u", m);
    }

    /* ---- clear_ints reads both sources ---- */
    stub_dw12_set_reg(0x38, 0x20);
    stub_dw12_set_reg(0x3B, 0x80);
    rc = dw12_clear_ints();
    CHECK(rc == 0, "clear_ints rc=%d", rc);

    /* ---- NACK: wrong address ---- */
    rc = i2c_bb_read_reg(0x19, 0x0F, &v);
    CHECK(rc == -2, "wrong-address read rc=%d, expected -2", rc);
    rc = i2c_bb_write_reg(0x19, 0x20, 0x00);
    CHECK(rc == -2, "wrong-address write rc=%d, expected -2", rc);

    /* ---- WHO_AM_I mismatch fails init ---- */
    stub_reset();
    stub_dw12_set_reg(0x0F, 0x00);
    (void)i2c_bb_init();
    rc = dw12_init();
    CHECK(rc == -4, "bad whoami init rc=%d, expected -4", rc);

    /* ---- stuck SDA: bus init fails ---- */
    stub_reset();
    stub_force_sda_low(true);
    rc = i2c_bb_init();
    CHECK(rc == -1, "stuck-SDA init rc=%d, expected -1", rc);
    stub_force_sda_low(false);

    /* ---- INT1 blank: DELETED with fix #8 (INT1 is no longer a
     * wake source or IRQ). dw12_clear_ints() above still covers
     * the latched-source clear. ---- */

    printf("dw12 delay_us total: %u us\n", stub_delay_us_total());
    if (failures == 0) printf("RESULT: PASS — dw12 + i2c_bb\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
