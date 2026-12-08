/* test_payload.c — payload + advert encoding.
 *
 * A known minute summary is encoded and compared byte-for-byte against
 * hand-computed values (see the comments — every expected byte is
 * derived in the test, not copied from the implementation). Also
 * covers: activity saturation at 255, battery rounding/clamping,
 * posture clamping, sequence little-endian order, and the 21-byte
 * advert layout (Flags + MSD, company ID 0xFFFF TEST-ONLY, collar
 * ID 2 B little-endian after the company ID, payload at adv[9..20]).
 * The advert buffer is 32 bytes, pre-filled 0xAA: on the OLD (fw-3)
 * code payload_build_adv writes only 19 bytes, so bytes 19-20 stay
 * 0xAA and the 21-byte checks FAIL deterministically (see the
 * fail-on-old-code note in the README FIX_LOG fw-4).
 * Exit 0 on pass, 1 on any failure.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "payload.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

static void check_bytes(const char *name, const uint8_t *got,
                        const uint8_t *exp, int len)
{
    for (int i = 0; i < len; i++) {
        if (got[i] != exp[i]) {
            failures++;
            printf("FAIL: %s byte %d: got 0x%02X, expected 0x%02X\n",
                   name, i, got[i], exp[i]);
        }
    }
}

int main(void)
{
    minute_summary_t m;
    uint8_t out[PAYLOAD_LEN];
    /* 32-byte buffer, pre-filled 0xAA: the fw-4 advert is 21 bytes;
     * on fw-3 code only 19 are written, so bytes 19-20 stay 0xAA
     * and the checks below fail deterministically (fail-on-old-code). */
    uint8_t adv[32];

    memset(&m, 0, sizeof(m));
    /* Hand-computed case:
     *   eat 12, rum 20, rest 22, walk 6 (sums to 60 s)
     *   posture mg: X +120 -> 12 (120/10), Y -350 -> -35, Z +920 -> 92
     *   activity 400 mg -> 400/4 = 100
     *   temp 31 C -> 31
     *   battery 3600 mV -> (3600-2500)/10 = 110
     *   sequence 0x1234 -> LE bytes 0x34, 0x12
     *   collar ID 0x0123 -> LE bytes 0x23, 0x01 at adv[7..8] */
    m.eat_s = 12; m.rum_s = 20; m.rest_s = 22; m.walk_s = 6;
    m.posture_mg[0] = 120; m.posture_mg[1] = -350; m.posture_mg[2] = 920;
    m.activity_mg = 400;
    m.temp_c = 31;
    m.vbat_mv = 3600;
    m.sequence = 0x1234;
    payload_build(&m, out);
    static const uint8_t exp12[12] = {
        12, 20, 22, 6, 12, 0xDD /* -35 */, 92, 100, 31, 110, 0x34, 0x12
    };
    check_bytes("payload", out, exp12, 12);

    /* Advert layout: Flags 02 01 06, MSD 11 FF FF FF, collar ID
     * 0x0123 LE, then the same 12-byte payload at adv[9..20]. */
    CHECK(PAYLOAD_ADV_DATA_LEN == 21,
          "PAYLOAD_ADV_DATA_LEN=%d (want 21)", PAYLOAD_ADV_DATA_LEN);
    memset(adv, 0xAA, sizeof(adv));
    payload_build_adv(&m, 0x0123, adv);
    static const uint8_t expadv[21] = {
        0x02, 0x01, 0x06,              /* Flags */
        0x11, 0xFF, 0xFF, 0xFF,        /* MSD len 17/type/company 0xFFFF */
        0x23, 0x01,                    /* collar ID 0x0123 LE */
        12, 20, 22, 6, 12, 0xDD, 92, 100, 31, 110, 0x34, 0x12
    };
    check_bytes("advert", adv, expadv, 21);
    CHECK(sizeof(adv) >= 21 && adv[20] == 0x12,
          "advert last byte is the sequence high byte 0x12");
    CHECK(adv[21] == 0xAA && adv[31] == 0xAA,
          "no write past the 21-byte advert (sentinel bytes intact)");

    /* Collar ID edges: 0 = "unset" advertises 0x00 0x00; 300
     * (0x012C, the top factory ID) and 65535 (not factory-settable,
     * but the encoder must still place it) are little-endian. */
    memset(adv, 0xAA, sizeof(adv));
    payload_build_adv(&m, 0, adv);
    CHECK(adv[7] == 0x00 && adv[8] == 0x00,
          "ID 0 (unset) advertises 0x00 0x00 at adv[7..8]");
    memset(adv, 0xAA, sizeof(adv));
    payload_build_adv(&m, 300, adv);
    CHECK(adv[7] == 0x2C && adv[8] == 0x01,
          "ID 300 -> 0x2C 0x01 at adv[7..8]");
    memset(adv, 0xAA, sizeof(adv));
    payload_build_adv(&m, 0xFFFF, adv);
    CHECK(adv[7] == 0xFF && adv[8] == 0xFF,
          "ID 0xFFFF -> 0xFF 0xFF at adv[7..8]");
    /* The payload itself does not move when the ID changes: same
     * minute summary, different ID -> payload bytes identical. */
    {
        uint8_t adv2[32];
        memset(adv2, 0xAA, sizeof(adv2));
        payload_build_adv(&m, 7, adv2);
        CHECK(memcmp(&adv[9], &adv2[9], 12) == 0,
              "payload bytes adv[9..20] identical for ID 0xFFFF and 7");
    }

    /* Activity saturation: 5000 mg -> 1250 steps -> 255 (max 1020 mg). */
    m.activity_mg = 5000;
    payload_build(&m, out);
    CHECK(out[7] == 255, "activity 5000mg -> %u, expected 255", out[7]);
    /* Just below saturation: 1020 mg -> 255; 1016 mg -> 254. */
    m.activity_mg = 1020;
    payload_build(&m, out);
    CHECK(out[7] == 255, "activity 1020mg -> %u", out[7]);
    m.activity_mg = 1016;
    payload_build(&m, out);
    CHECK(out[7] == 254, "activity 1016mg -> %u, expected 254", out[7]);
    m.activity_mg = 0;
    payload_build(&m, out);
    CHECK(out[7] == 0, "activity 0 -> %u", out[7]);

    /* Battery: rounding is truncation toward zero (integer division);
     * clamp at both ends. */
    m.vbat_mv = 2500; payload_build(&m, out);
    CHECK(out[9] == 0, "battery 2500 -> %u", out[9]);
    m.vbat_mv = 2505; payload_build(&m, out);
    CHECK(out[9] == 0, "battery 2505 -> %u (truncates)", out[9]);
    m.vbat_mv = 2515; payload_build(&m, out);
    CHECK(out[9] == 1, "battery 2515 -> %u", out[9]);
    m.vbat_mv = 2400; payload_build(&m, out);
    CHECK(out[9] == 0, "battery 2400 clamps to %u", out[9]);
    m.vbat_mv = 5100; payload_build(&m, out);
    CHECK(out[9] == 255, "battery 5100 clamps to %u", out[9]);

    /* Posture clamping: +-2000 mg -> +127 / -128. Rounding: 125 mg -> 13. */
    m.posture_mg[0] = 2000; m.posture_mg[1] = -2000; m.posture_mg[2] = 125;
    payload_build(&m, out);
    CHECK(out[4] == 127, "posture +2000mg -> %u", out[4]);
    CHECK((int8_t)out[5] == -128, "posture -2000mg -> %d", (int8_t)out[5]);
    CHECK(out[6] == 13, "posture +125mg -> %u (rounds to 13)", out[6]);

    /* Temperature passes through as int8 (trend-only byte). */
    m.temp_c = -40;
    payload_build(&m, out);
    CHECK((int8_t)out[8] == -40, "temp -40 -> %d", (int8_t)out[8]);

    /* Sequence 0x0000 / 0xFFFF edges. */
    m.sequence = 0x0000;
    payload_build(&m, out);
    CHECK(out[10] == 0x00 && out[11] == 0x00, "seq 0x0000 LE");
    m.sequence = 0xFFFF;
    payload_build(&m, out);
    CHECK(out[10] == 0xFF && out[11] == 0xFF, "seq 0xFFFF LE");

    if (failures == 0) printf("RESULT: PASS — payload\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
