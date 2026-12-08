/* test_start_delay.c — start_delay_ms() (fix #5).
 *
 * Verifies: deterministic (same MAC + boot -> same delay), in
 * range 0..10000, sensitive to both the MAC and the boot counter,
 * and SPREAD: 100 distinct MACs must cover the range (min < 1000,
 * max > 9000) with no degenerate clustering — a herd powered on
 * together must not share a delay. Exit 0 on pass, 1 on failure.
 */
#include <stdio.h>
#include <stdint.h>
#include "start_delay.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

int main(void)
{
    uint8_t mac[6] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };

    uint32_t d1 = start_delay_ms(mac, 6, 7);
    uint32_t d2 = start_delay_ms(mac, 6, 7);
    CHECK(d1 == d2, "deterministic: %u vs %u", d1, d2);
    CHECK(d1 <= 10000, "in range: %u", d1);

    /* MAC sensitivity: one byte differs -> a different delay. */
    uint8_t mac2[6] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x67 };
    CHECK(start_delay_ms(mac2, 6, 7) != d1,
          "MAC-sensitive: last-byte change kept %u", d1);
    /* Boot-count sensitivity. */
    CHECK(start_delay_ms(mac, 6, 8) != d1,
          "boot-sensitive: boot 8 kept %u", d1);
    /* NULL address still yields a valid delay (boot counter only). */
    uint32_t dnull = start_delay_ms(NULL, 0, 7);
    CHECK(dnull <= 10000, "NULL MAC in range: %u", dnull);

    /* Spread over 100 distinct MACs (same boot counter). */
    uint32_t mn = 10001, mx = 0;
    int buckets[10] = { 0 };
    for (int i = 0; i < 100; i++) {
        uint8_t m[6] = { 0xAA, 0xBB, (uint8_t)i,
                         (uint8_t)(i >> 2), 0x01, 0x02 };
        uint32_t d = start_delay_ms(m, 6, 1);
        if (d < mn) mn = d;
        if (d > mx) mx = d;
        buckets[d / 1000]++;
    }
    int empty = 0;
    for (int b = 0; b < 10; b++) if (buckets[b] == 0) empty++;
    CHECK(mn < 1000 && mx > 9000,
          "spread: min %u max %u over 100 MACs (want <1000, >9000)",
          mn, mx);
    CHECK(empty <= 1,
          "spread: %d empty 1 s buckets out of 10 (want <= 1)", empty);
    printf("100-MAC spread: min %u ms, max %u ms, buckets:",
           mn, mx);
    for (int b = 0; b < 10; b++) printf(" %d", buckets[b]);
    printf("\n");

    if (failures == 0) printf("RESULT: PASS — start_delay\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
