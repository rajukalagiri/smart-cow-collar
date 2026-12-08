/* start_delay.c — FNV-1a hash of BD_ADDR + boot counter, mod 10001.
 *
 * FNV-1a (32-bit, offset 2166136261, prime 16777619) is a standard
 * non-cryptographic hash with good avalanche for short inputs;
 * taking it mod 10001 gives a 0..10000 ms delay. The delay is NOT
 * a security random — it only needs to spread collars across the
 * 10 s advert interval, and a hash of a unique MAC does that
 * (host test: 100 distinct MACs spread across the range).
 */
#include "start_delay.h"
#include <stddef.h>  /* NULL */

uint32_t start_delay_ms(const uint8_t *bd_addr, uint8_t bd_len,
                        uint16_t boot_count)
{
    uint32_t h = 2166136261u;  /* FNV offset basis */
    if (bd_addr != NULL) {
        for (uint8_t i = 0; i < bd_len; i++) {
            h ^= bd_addr[i];
            h *= 16777619u;    /* FNV prime */
        }
    }
    /* Boot counter last, so a re-flashed MAC (same address, new
     * counter) still moves. Low byte first. */
    h ^= (uint8_t)(boot_count & 0xFFu);
    h *= 16777619u;
    h ^= (uint8_t)((boot_count >> 8) & 0xFFu);
    h *= 16777619u;
    return h % 10001u;  /* 0..10000 ms */
}
