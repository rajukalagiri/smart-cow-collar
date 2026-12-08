/* hal_stub.h — host stubs for the HAL (host tests only).
 *
 * Provides: GPIO mock (pins + pull-ups), a fake DW12 I2C slave
 * (register map, ACK/NACK, auto-increment, soft-reset auto-clear),
 * a fake millisecond clock, hal_delay_us counting, RAM-backed SNV and
 * RAM-backed raw flash. The DW12 slave is a real bus-level emulator:
 * it watches SCL/SDA transitions produced by i2c_bb.c, so test_dw12
 * exercises the actual bit-bang timing/sequencing, not a shortcut.
 */
#ifndef HAL_STUB_H
#define HAL_STUB_H

#include <stdint.h>
#include <stdbool.h>
#include "hal_phy6252.h"

/* Reset all stub state (GPIO, slave, clock, SNV, flash, logs). */
void stub_reset(void);

/* Fake millisecond clock. */
uint32_t stub_millis(void);
void stub_advance_ms(uint32_t ms);

/* Total microseconds passed to hal_delay_us() since stub_reset(). */
uint32_t stub_delay_us_total(void);

/* Fake DW12 register map. */
void stub_dw12_set_reg(uint8_t reg, uint8_t val);
uint8_t stub_dw12_get_reg(uint8_t reg);

/* Log of register WRITES the slave received (addr is always 0x18). */
int stub_dw12_write_count(void);
void stub_dw12_write_at(int i, uint8_t *reg, uint8_t *val);

/* Force the SDA line low (stuck-bus fault injection). */
void stub_force_sda_low(bool force);

/* Fault injection (fix round v4.5-fw-1, A6 / N5): arm a one-shot
 * NACK of the READ address byte of the next burst read (the
 * read phase of i2c_bb_read_multi aborts before any sample is
 * clocked out); count how many times it fired. */
void stub_dw12_fail_next_read_addr(void);
uint32_t stub_dw12_read_addr_nack_count(void);

/* ---- fix-round test accessors (review a9, B1, B2) ---- */
/* Number of hal_gpio_pin_init() calls since stub_reset(). */
int stub_pin_init_count(void);
/* Last pull type set on a pin (gpio_pupd_e), or -1. */
int stub_pin_pull(gpio_pin_e pin);
/* 1 if the pin was registered for GPIO retention, else 0. */
int stub_pin_retained(gpio_pin_e pin);
/* Raw AP_GPIO register bits for a pin (0/1, or -1). */
int stub_gpio_dr_bit(gpio_pin_e pin);
int stub_gpio_ddr_bit(gpio_pin_e pin);
/* Load FIFO samples (12-bit values) into the fake DW12 map,
 * left-justified (x16) as the chip outputs them; sets 0x2F. */
void stub_dw12_load_fifo_samples(const int16_t *x, const int16_t *y,
                                 const int16_t *z, uint8_t n);

/* Flash-FS free space for the pre-write gate (fix round v4.4-fw-3):
 * script the value hal_fs_get_free_size() returns. */
void stub_fs_set_free_size(uint32_t free_size);

#endif /* HAL_STUB_H */
