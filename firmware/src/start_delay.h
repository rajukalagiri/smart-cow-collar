/* start_delay.h — random start delay after reset (fix #5).
 *
 * A herd of collars all powered on together (reed reset at the
 * barn, battery insertion at the factory) would otherwise all
 * advertise and all sample on the same 10 s grid, colliding at
 * the gateways and aliasing the guard samples. Each collar waits
 * a deterministic-but-different 0-10 s after reset before it
 * advertises, derived from its own Bluetooth address plus its
 * boot counter, so the herd spreads out and a single collar's
 * delay is stable across reboots only if its boot counter does
 * not change (it does change, which is fine — the point is the
 * spread, not a fixed per-collar slot).
 *
 * Portable: no SDK calls (FNV-1a hash). The app reads the BD_ADDR
 * through hal_get_bd_addr(); if that fails, the boot counter alone
 * still spreads the herd (different collars boot at different
 * counts only by luck — the MAC is the real entropy, and a failed
 * read is a bug to fix, not a mode to rely on).
 */
#ifndef COLLAR_START_DELAY_H
#define COLLAR_START_DELAY_H

#include <stdint.h>

/* Delay in milliseconds, 0..10000 inclusive, from the 6-byte
 * Bluetooth device address (bd_addr may be NULL if unreadable)
 * and the boot counter (16-bit, from flash_store). */
uint32_t start_delay_ms(const uint8_t *bd_addr, uint8_t bd_len,
                        uint16_t boot_count);

#endif /* COLLAR_START_DELAY_H */
