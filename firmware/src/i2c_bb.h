/* i2c_bb.h — bit-banged I2C master on P11 (SCL) / P14 (SDA).
 *
 * The SDK's software I2C (components/driver/i2c/i2c_io.c) is BROKEN and
 * must never be used: its pins are #defined to GPIO_DUMMY and its SDA_H /
 * SDA_L macros drive SCL (SDA_H = TWI_SCL_HIGH(), SDA_L = TWI_SCL_LOW()).
 * The hardware I2C peripheral (hal_i2c_*, i2c.h) was not used either: its
 * pin-mux for P11/P14 was not verified in this task, and a bit-bang master
 * on the two dedicated pins is fully sufficient at the 31-sample burst
 * sizes here. If the hardware peripheral is ever adopted, it replaces
 * this file — nothing above it (dw12.c) depends on how the bytes move.
 *
 * Electrical: SDA/SCL are open-drain. "Drive LOW" = pin as output, 0.
 * "Release" = pin as input, floating; the board's 10k pull-ups (R2/R3)
 * pull the line high. The driver never drives a line high.
 *
 * Depends ONLY on the fast-path HAL in hal_gpio_fast.h
 * (hal_i2c_fast_init/scl/sda + hal_gpio_read) and hal_delay_us.
 * It never calls hal_gpio_pin_init() per edge (review a9).
 *
 * Timing note (read before changing I2C_BB_HALF_US):
 *   The delay is hal_delay_us() = SDK WaitUs() on target, a hardware
 *   timer delay — NOT a CPU-cycle loop. That is deliberate: the PHY6252
 *   CPU clock on the PB-03F could NOT be verified from the PB-03F
 *   datasheet in this task (clock.h offers SYS_CLK_XTAL_16M as one
 *   option among several; no default is stated for the module), so no
 *   cycle-counted loop is used anywhere and there is no 16 MHz
 *   calibration constant to get wrong. The cost is WaitUs() granularity
 *   plus the GPIO call overhead on every half-bit: the EFFECTIVE bus
 *   rate must be measured on the bench with a scope/logic analyser
 *   (T2). Target: >= 400 kHz effective (POWER_BUDGET.md: at 200 kHz the
 *   FIFO read costs ~10 uA, at 100 kHz ~20 uA — the 400 kHz target is
 *   what keeps the 12.5 Hz average at ~31 uA instead of ~36 uA).
 *   If the measured rate is below 400 kHz, first check whether WaitUs()
 *   rounds 1 us up (try I2C_BB_HALF_US = 0 with a minimal NOP pad —
 *   NOT done here because it would reintroduce the unverified clock
 *   assumption), and only then consider the hardware I2C peripheral.
 *   I2C_BB_HALF_US is the single named tuning constant for this.
 *
 * Return values: 0 ok, -1 bus error (SDA/SCL stuck), -2 NACK (no slave
 * answered — wrong address or DW12 not powered), -3 timeout (clock
 * stretch exceeded I2C_BB_STRETCH_US).
 */
#ifndef I2C_BB_H
#define I2C_BB_H

#include <stdint.h>
#include <stddef.h>
#include "hal_phy6252.h"

/* Half-bit delay in microseconds. 400 kHz -> 1.25 us per half-bit;
 * 1 us nominal plus GPIO overhead lands near the target — measure it. */
#ifndef I2C_BB_HALF_US
#define I2C_BB_HALF_US  1
#endif
/* Longest time to wait for a slave to release SCL (clock stretching). */
#define I2C_BB_STRETCH_US  1000

/* Configure P11/P14 as open-drain I2C lines, both released (idle high).
 * Call once at power-on, before any dw12 access. Returns 0, or <0 if
 * either line reads low while idle (bus stuck / DW12 holding SDA). */
int i2c_bb_init(void);

/* Write one register: START, addr|W, reg, val, STOP. */
int i2c_bb_write_reg(uint8_t addr, uint8_t reg, uint8_t val);
/* Read one register: START, addr|W, reg, REPEATED-START, addr|R, byte, STOP. */
int i2c_bb_read_reg(uint8_t addr, uint8_t reg, uint8_t *val);
/* Burst read: same as read_reg but `len` bytes with auto-increment,
 * ACK after every byte except the last (NACK), then STOP. The DW12
 * auto-increments its register address (CTRL2 IF_ADD_INC, default 1;
 * dw12_init() writes it explicitly). */
int i2c_bb_read_multi(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len);

#endif /* I2C_BB_H */
