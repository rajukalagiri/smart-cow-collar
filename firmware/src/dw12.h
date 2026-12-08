/* dw12.h — LIS2DW12 accelerometer driver (U2) over the bit-bang I2C.
 *
 * Register values: v4.4-pcb/README.md §3.2 register table, verified
 * against the LIS2DW12 datasheet DS11811 Rev 8 (research/
 * LIS2DW12-datasheet.pdf) — see docs/SDK_NOTES.md for the per-register
 * datasheet section. I2C address 0x18 (SA0 = GND).
 *
 * HARD RULE (README §3.2, sim §2.4): classification NEVER waits on INT1
 * and FIFO reads are NEVER gated on INT1 or the sleep state. Gating
 * halves rumination recall (0.810 -> 0.430 in the v4.4 sim). INT1 is a
 * motion/"alive" flag and the optional storage wake only. The driver
 * therefore has no "wait for INT1" path at all; the app reads the FIFO
 * on the INT2 watermark and classifies every completed 10 s window.
 *
 * Return values: 0 ok, <0 error (same codes as i2c_bb.h: -2 NACK,
 * -3 timeout; -4 WHO_AM_I mismatch; -5 reset did not clear).
 */
#ifndef DW12_H
#define DW12_H

#include <stdint.h>
#include <stdbool.h>
#include "collar.h"

/* Registers (DS11811 §8 register map). */
#define DW12_REG_WHO_AM_I     0x0F
#define DW12_REG_CTRL1        0x20
#define DW12_REG_CTRL2        0x21
#define DW12_REG_CTRL4        0x23
#define DW12_REG_CTRL5        0x24
#define DW12_REG_CTRL6        0x25
#define DW12_REG_OUT_T        0x26  /* 8-bit temp, 1 C/LSB, 0 = 25 C */
#define DW12_REG_FIFO_CTRL    0x2E
#define DW12_REG_FIFO_SAMPLES 0x2F
#define DW12_REG_WAKE_UP_THS  0x34
#define DW12_REG_WAKE_UP_DUR  0x35
#define DW12_REG_WAKE_UP_SRC  0x38
#define DW12_REG_ALL_INT_SRC  0x3B
#define DW12_REG_CTRL7        0x3F
#define DW12_REG_OUT_X_L      0x28  /* burst-read base: X_L..Z_H */

/* CTRL2 bits. */
#define DW12_CTRL2_SOFT_RESET 0x40
#define DW12_CTRL2_IF_ADD_INC 0x04  /* auto-increment, default 1 */

/* Init values (README §3.2). CTRL1 depends on the ODR build flag:
 * 12.5 Hz (default) 0x20: ODR 0010, Low-Power, LP1.
 * 25 Hz (COLLAR_ODR_25HZ) 0x30: ODR 0011, Low-Power, LP1. */
#if COLLAR_ODR_25HZ
#define DW12_CTRL1_VALUE  0x30
#else
#define DW12_CTRL1_VALUE  0x20
#endif
#define DW12_CTRL6_VALUE      0x00  /* +-2 g, LOW_NOISE 0 */
#define DW12_CTRL4_VALUE      0x20  /* INT1_WU on P7 */
#define DW12_CTRL5_VALUE      0x02  /* INT2_FTH on P24 */
#define DW12_FIFO_CTRL_VALUE  0xDF  /* Continuous mode, FTH 31 */
#define DW12_WAKE_UP_THS_VALUE 0x02 /* WK_THS 2 = 62.5 mg */
#define DW12_WAKE_UP_DUR_VALUE 0x01 /* SLEEP_DUR 1 = (16+512)/12.5 =
                                        * 42.24 s @12.5 Hz (DS11811
                                        * Table 71: 1 LSB = 512/ODR
                                        * ON TOP of the 16/ODR base
                                        * — the old "40.96 s" omitted
                                        * the base). Moot anyway:
                                        * SLEEP_ON is 0, so the
                                        * duration does nothing. */
#define DW12_CTRL7_VALUE      0x20  /* INTERRUPTS_ENABLE */

/* INT1 blank: DELETED (fix #8). INT1 is no longer a wake source or
 * IRQ, so there is no 500 ms power-up blank and no blank
 * bookkeeping. dw12_clear_ints() below is still called once after
 * a successful dw12_init() to clear any latched sources. */

/* Full init: soft-reset via CTRL2 bit 6 FIRST, poll until the reset bit
 * clears, write CTRL2 IF_ADD_INC (guarantees burst auto-increment),
 * configure the registers in table order, then verify WHO_AM_I == 0x44.
 * The I2C bus must already be up (i2c_bb_init). */
int dw12_init(void);
/* Raw WHO_AM_I read (0x0F). */
int dw12_whoami(uint8_t *val);
/* Clear latched interrupt sources: read WAKE_UP_SRC (38h) and
 * ALL_INT_SRC (3Bh). Called once after a successful dw12_init(). */
int dw12_clear_ints(void);
/* Burst-read `n` FIFO samples (oldest first in Continuous mode),
 * 6 bytes/sample from 0x28, little-endian X/Y/Z. `n` must be <= 32
 * (the FIFO depth). The caller supplies arrays of at least n int16. */
int dw12_read_fifo(int16_t *x, int16_t *y, int16_t *z, uint8_t n);
/* Number of unread FIFO samples (FIFO_SAMPLES Diff[5:0], 0..32). */
int dw12_fifo_samples(uint8_t *n);
/* Die temperature in whole degrees C: 25 + (int8)OUT_T. Trend-only:
 * uncalibrated offset up to +-15 C (datasheet Table 5); do not use
 * for alarms or absolute C without a per-unit calibration. */
int dw12_read_temp_c(int8_t *temp_c);

#endif /* DW12_H */
