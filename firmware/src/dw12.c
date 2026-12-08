/* dw12.c — LIS2DW12 driver. See dw12.h for the register table sources
 * and the never-gate-on-INT1 rule.
 *
 * Init order (README §3.2): soft-reset FIRST (CTRL2 bit 6), wait for
 * the reset bit to clear, then configure, then verify WHO_AM_I.
 * CTRL2 IF_ADD_INC is written explicitly (0x04) after the reset even
 * though it is the power-on default — the burst FIFO read depends on
 * auto-increment, and a reset must never silently leave it off.
 */
#include "dw12.h"
#include "i2c_bb.h"

/* (INT1 blank state deleted with fix #8 — see dw12.h.) */

int dw12_whoami(uint8_t *val)
{
    if (val == NULL) return -1;
    return i2c_bb_read_reg(DW12_I2C_ADDR, DW12_REG_WHO_AM_I, val);
}

int dw12_clear_ints(void)
{
    uint8_t v;
    int rc = i2c_bb_read_reg(DW12_I2C_ADDR, DW12_REG_WAKE_UP_SRC, &v);
    if (rc != 0) return rc;
    return i2c_bb_read_reg(DW12_I2C_ADDR, DW12_REG_ALL_INT_SRC, &v);
}

int dw12_init(void)
{
    int rc;
    uint8_t v;

    /* 1. Soft-reset FIRST. */
    rc = i2c_bb_write_reg(DW12_I2C_ADDR, DW12_REG_CTRL2,
                          DW12_CTRL2_SOFT_RESET);
    if (rc != 0) return rc;

    /* 2. Poll CTRL2 until the SOFT_RESET bit clears (the datasheet
     * auto-clears it when the reset completes). Each read is a full
     * I2C transaction (~tens of microseconds), so 100 polls is ample;
     * if it never clears the part is not answering properly. */
    for (int i = 0; i < 100; i++) {
        rc = i2c_bb_read_reg(DW12_I2C_ADDR, DW12_REG_CTRL2, &v);
        if (rc != 0) return rc;
        if ((v & DW12_CTRL2_SOFT_RESET) == 0) break;
        if (i == 99) return -5;
    }

    /* 3. Guarantee register auto-increment for burst reads. */
    rc = i2c_bb_write_reg(DW12_I2C_ADDR, DW12_REG_CTRL2,
                          DW12_CTRL2_IF_ADD_INC);
    if (rc != 0) return rc;

    /* 4. Configure in table order (README §3.2). */
    static const uint8_t cfg[][2] = {
        { DW12_REG_CTRL1,       DW12_CTRL1_VALUE },
        { DW12_REG_CTRL6,       DW12_CTRL6_VALUE },
        { DW12_REG_CTRL4,       DW12_CTRL4_VALUE },
        { DW12_REG_CTRL5,       DW12_CTRL5_VALUE },
        { DW12_REG_FIFO_CTRL,   DW12_FIFO_CTRL_VALUE },
        { DW12_REG_WAKE_UP_THS, DW12_WAKE_UP_THS_VALUE },
        { DW12_REG_WAKE_UP_DUR, DW12_WAKE_UP_DUR_VALUE },
        { DW12_REG_CTRL7,       DW12_CTRL7_VALUE },
    };
    for (unsigned i = 0; i < sizeof(cfg) / sizeof(cfg[0]); i++) {
        rc = i2c_bb_write_reg(DW12_I2C_ADDR, cfg[i][0], cfg[i][1]);
        if (rc != 0) return rc;
    }

    /* 5. Verify the part is really a LIS2DW12. */
    rc = dw12_whoami(&v);
    if (rc != 0) return rc;
    if (v != DW12_WHO_AM_I) return -4;
    return 0;
}

int dw12_read_fifo(int16_t *x, int16_t *y, int16_t *z, uint8_t n)
{
    /* 32 samples x 6 bytes: the largest single burst the app asks for
     * (FIFO_CTRL FTH = 31, so n <= 31 in practice; 32 is the FIFO depth). */
    uint8_t buf[32 * 6];
    if (x == NULL || y == NULL || z == NULL || n == 0 || n > 32) return -1;
    int rc = i2c_bb_read_multi(DW12_I2C_ADDR, DW12_REG_OUT_X_L, buf,
                               (uint8_t)(n * 6));
    if (rc != 0) return rc;
    /* Oldest sample first (Continuous mode, datasheet §6.4): each
     * sample is X_L, X_H, Y_L, Y_H, Z_L, Z_H, little-endian.
     * LP1 data is 12-bit LEFT-JUSTIFIED in the 16-bit register
     * (datasheet §6.1.1: 12-bit resolution, 0.976 mg/digit at
     * +-2 g; ST driver: (lsb >> 4) * 0.976). Shift each axis right
     * by 4 (arithmetic) BEFORE the caller multiplies by
     * DW12_LSB_MG_X1000 — without the shift 1 g reads as ~16 g
     * (review B1, CRITICAL). The host .bin files carry the same
     * left-justified format as the chip; the host tests shift them
     * explicitly to mirror this function. */
    for (uint8_t i = 0; i < n; i++) {
        int16_t rx = (int16_t)((uint16_t)buf[i * 6 + 0]
                               | ((uint16_t)buf[i * 6 + 1] << 8));
        int16_t ry = (int16_t)((uint16_t)buf[i * 6 + 2]
                               | ((uint16_t)buf[i * 6 + 3] << 8));
        int16_t rz = (int16_t)((uint16_t)buf[i * 6 + 4]
                               | ((uint16_t)buf[i * 6 + 5] << 8));
        x[i] = (int16_t)(rx >> 4);
        y[i] = (int16_t)(ry >> 4);
        z[i] = (int16_t)(rz >> 4);
    }
    return 0;
}

int dw12_fifo_samples(uint8_t *n)
{
    uint8_t v;
    if (n == NULL) return -1;
    int rc = i2c_bb_read_reg(DW12_I2C_ADDR, DW12_REG_FIFO_SAMPLES, &v);
    if (rc != 0) return rc;
    *n = (uint8_t)(v & 0x3F);  /* Diff[5:0] */
    return 0;
}

int dw12_read_temp_c(int8_t *temp_c)
{
    uint8_t v;
    if (temp_c == NULL) return -1;
    int rc = i2c_bb_read_reg(DW12_I2C_ADDR, DW12_REG_OUT_T, &v);
    if (rc != 0) return rc;
    /* OUT_T (26h): two's complement, 1 C/LSB, 0 LSB = 25 C (DS §8.10). */
    *temp_c = (int8_t)(25 + (int8_t)v);
    return 0;
}

/* INT1 blank bookkeeping: DELETED (fix #8) — see dw12.h. */
