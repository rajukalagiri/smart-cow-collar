/* test_flash_store.c — flash_store.c (record v4) against the stub SNV.
 *
 * Verifies (fix #6, fix #3; v4 in fix round v4.4-fw-4):
 *   - Round-trip save/load of the v4 record (all fields, incl. the
 *     collar ID added in v4).
 *   - CRC corruption -> defaults (rc -3).
 *   - A v1 record (old layout, standing_ref, no boot_count) and a
 *     v2 record (mean, no median) are REJECTED (rc -2) and defaults
 *     are used — never silently reused.
 *   - A v3 record is MIGRATED (rc 0): all fields copied, collar_id
 *     = 0 ("unset"), and should_save() stays true so the normal
 *     save discipline re-saves it as v4.
 *   - flash_store_should_save(): true on boot_count change,
 *     low_battery change, collar_id change, gravity-mean move
 *     > 20 mg, gravity-median move > 20 mg, or 256 min elapsed;
 *     FALSE otherwise — including a 300-minute loop with an
 *     unchanged record, which must trigger NOTHING before minute
 *     256: the proof there is no per-minute write.
 * Exit 0 on pass, 1 on any failure.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "flash_store.h"
#include "hal_stub.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

/* CRC-16/CCITT (same algorithm as flash_store.c, re-implemented here
 * so the test does not share code with the unit under test). */
static uint16_t test_crc16(const uint8_t *p, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)p[i] << 8;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021)
                                 : (uint16_t)(crc << 1);
    }
    return crc;
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

int main(void)
{
    collar_store_t st, out;
    int rc;

    stub_reset();

    /* ---- nothing saved yet: should_save is true ---- */
    flash_store_defaults(&st);
    CHECK(flash_store_should_save(&st, 0),
          "fresh boot (nothing saved) should save");

    /* ---- defaults (fix round v4.4-fw-3, N3: G24_C seed) ---- */
    CHECK(st.sequence == 0 && st.boot_count == 0
          && st.gravity_mean_mg[0] == -68 && st.gravity_mean_mg[1] == 709
          && st.gravity_mean_mg[2] == 449
          && st.gravity_median_mg[0] == -68
          && st.gravity_median_mg[1] == 709
          && st.gravity_median_mg[2] == 449 && st.low_battery == 0
          && st.collar_id == 0,
          "defaults: seq 0, boot 0, mean (-68,709,449), median (-68,709,449), low 0, id 0 (unset)");

    /* ---- round-trip (v4, incl. collar ID) ---- */
    st.vbat_cal_offset_mv = -15;
    st.sequence = 1234;
    st.boot_count = 7;
    st.gravity_mean_mg[0] = 100;
    st.gravity_mean_mg[1] = -200;
    st.gravity_mean_mg[2] = 950;
    st.gravity_median_mg[0] = 90;
    st.gravity_median_mg[1] = -190;
    st.gravity_median_mg[2] = 940;
    st.low_battery = 1;
    st.collar_id = 42;
    rc = flash_store_save(&st);
    CHECK(rc == 0, "save rc=%d", rc);
    rc = flash_store_load(&out);
    CHECK(rc == 0, "load rc=%d", rc);
    CHECK(out.vbat_cal_offset_mv == -15 && out.sequence == 1234
          && out.boot_count == 7 && out.gravity_mean_mg[0] == 100
          && out.gravity_mean_mg[1] == -200
          && out.gravity_mean_mg[2] == 950
          && out.gravity_median_mg[0] == 90
          && out.gravity_median_mg[1] == -190
          && out.gravity_median_mg[2] == 940 && out.low_battery == 1
          && out.collar_id == 42,
          "round-trip fields match (incl. median and collar ID 42)");
    /* Simulated reboot: a fresh in-RAM store loads the same record
     * from SNV — the ID survives the reboot. (The stub SNV is
     * RAM-backed and is NOT cleared here; only the RAM store is
     * discarded, exactly like a power cycle.) */
    {
        collar_store_t rebooted;
        rc = flash_store_load(&rebooted);
        CHECK(rc == 0 && rebooted.collar_id == 42
              && rebooted.sequence == 1234 && rebooted.boot_count == 7,
              "reboot round-trip: ID 42 survives (got id %u, seq %u)",
              rebooted.collar_id, rebooted.sequence);
    }

    /* ---- should_save: unchanged record, minutes 0..300 ----
     * No trigger before minute 256 — that is the proof there is no
     * per-minute write. (After 256 should_save stays true until a
     * save + note_saved() resets the timer; the app saves once at
     * 256 and the clock restarts — see the note_saved test below.) */
    {
        int early = 0;
        uint32_t first_trigger = 0;
        for (uint32_t m = 0; m <= 300; m++) {
            if (flash_store_should_save(&out, m)) {
                if (first_trigger == 0) first_trigger = m;
                if (m < 256) early++;
            }
        }
        CHECK(early == 0 && first_trigger == 256,
              "unchanged record: %d trigger(s) before min 256, first "
              "at %u (want 0 before, first at 256)", early, first_trigger);
    }

    /* ---- triggers: boot_count, flag, ID, mean move, boundary ---- */
    st = out;
    st.boot_count = 8;
    CHECK(flash_store_should_save(&st, 10),
          "boot_count change triggers a save");
    st = out;
    st.low_battery = 0;
    CHECK(flash_store_should_save(&st, 10),
          "low_battery change triggers a save");
    st = out;
    st.collar_id = 43;
    CHECK(flash_store_should_save(&st, 10),
          "collar_id change (42 -> 43) triggers a save");
    st = out;
    st.collar_id = 0;
    CHECK(flash_store_should_save(&st, 10),
          "collar_id change (42 -> 0) triggers a save");
    st = out;
    st.gravity_mean_mg[1] = -200 + 20;
    CHECK(!flash_store_should_save(&st, 10),
          "mean move of exactly 20 mg does NOT trigger");
    st.gravity_mean_mg[1] = -200 + 21;
    CHECK(flash_store_should_save(&st, 10),
          "mean move of 21 mg triggers a save");
    st = out;
    st.gravity_median_mg[2] = 940 + 20;
    CHECK(!flash_store_should_save(&st, 10),
          "median move of exactly 20 mg does NOT trigger");
    st.gravity_median_mg[2] = 940 + 21;
    CHECK(flash_store_should_save(&st, 10),
          "median move of 21 mg triggers a save");
    st = out;
    CHECK(!flash_store_should_save(&st, 255),
          "minute 255: no periodic save yet");
    CHECK(flash_store_should_save(&st, 256),
          "minute 256: periodic save fires");

    /* ---- note_saved restarts the clock ---- */
    flash_store_note_saved(&out, 10);
    CHECK(!flash_store_should_save(&out, 10),
          "just-saved record does not re-trigger");
    CHECK(!flash_store_should_save(&out, 265),
          "minute 265 (255 after save): no save yet");
    CHECK(flash_store_should_save(&out, 266),
          "minute 266 (256 after save): periodic save fires");

    /* ---- CRC corruption -> defaults ---- */
    {
        uint8_t buf[44];
        CHECK(hal_snv_read(FLASH_STORE_SNV_ID, sizeof(buf), buf) == 0,
              "read back the stored record");
        buf[10] ^= 0x01;  /* flip a bit in gravity_mean_mg[0] */
        CHECK(hal_snv_write(FLASH_STORE_SNV_ID, sizeof(buf), buf) == 0,
              "write back the corrupted record");
        rc = flash_store_load(&out);
        CHECK(rc == -3, "corrupt record load rc=%d (want -3)", rc);
        CHECK(out.sequence == 0 && out.boot_count == 0
              && out.gravity_mean_mg[0] == -68
              && out.gravity_mean_mg[1] == 709
              && out.gravity_mean_mg[2] == 449
              && out.collar_id == 0,
              "corrupt record -> defaults (G24_C seed, ID 0)");
    }

    /* ---- v1 record rejected ---- */
    {
        /* v1 layout (26 bytes): magic, version=1, cal, sequence,
         * standing_ref_mg[3], low_battery, reserved, crc(over 0..23).
         * Stored as 40 bytes (pad) so the read succeeds and the
         * VERSION check is what rejects it. */
        uint8_t buf[40];
        memset(buf, 0, sizeof(buf));
        put32(buf + 0, 0x434F4C4Cu);
        put16(buf + 4, 1);          /* version 1 */
        put16(buf + 6, (uint16_t)-15);
        put16(buf + 8, 1234);
        put32(buf + 10, 100);
        put32(buf + 14, (uint32_t)-200);
        put32(buf + 18, 950);
        buf[22] = 1;
        put16(buf + 24, test_crc16(buf, 24));
        CHECK(hal_snv_write(FLASH_STORE_SNV_ID, sizeof(buf), buf) == 0,
              "write a v1 record");
        rc = flash_store_load(&out);
        CHECK(rc == -2, "v1 record load rc=%d (want -2)", rc);
        CHECK(out.sequence == 0 && out.boot_count == 0
              && out.gravity_mean_mg[0] == -68
              && out.gravity_mean_mg[2] == 449,
              "v1 record -> defaults (standing ref NOT reused)");
    }

    /* ---- v2 record rejected (mean, no median) ---- */
    {
        /* v2 layout (28 bytes): magic, version=2, cal, sequence,
         * boot_count, gravity_mean_mg[3], low_battery, reserved,
         * crc(over 0..25). Stored as 40 bytes (pad) so the read
         * succeeds and the VERSION check is what rejects it. */
        uint8_t buf[40];
        memset(buf, 0, sizeof(buf));
        put32(buf + 0, 0x434F4C4Cu);
        put16(buf + 4, 2);          /* version 2 */
        put16(buf + 6, (uint16_t)-15);
        put16(buf + 8, 1234);
        put16(buf + 10, 7);
        put32(buf + 12, 100);
        put32(buf + 16, (uint32_t)-200);
        put32(buf + 20, 950);
        buf[24] = 1;
        put16(buf + 26, test_crc16(buf, 26));
        CHECK(hal_snv_write(FLASH_STORE_SNV_ID, sizeof(buf), buf) == 0,
              "write a v2 record");
        rc = flash_store_load(&out);
        CHECK(rc == -2, "v2 record load rc=%d (want -2)", rc);
        CHECK(out.sequence == 0 && out.boot_count == 0
              && out.gravity_mean_mg[2] == 449
              && out.gravity_median_mg[2] == 449,
              "v2 record -> defaults (no median to reuse)");
    }

    /* ---- v3 record MIGRATED (fw-4), not rejected ---- */
    {
        /* v3 layout (40 bytes): magic, version=3, cal, sequence,
         * boot_count, gravity_mean_mg[3], gravity_median_mg[3],
         * low_battery, reserved, crc(over 0..37). Built by hand
         * here so the test does not share code with the loader. */
        uint8_t buf[40];
        memset(buf, 0, sizeof(buf));
        put32(buf + 0, 0x434F4C4Cu);
        put16(buf + 4, 3);          /* version 3 */
        put16(buf + 6, (uint16_t)-15);
        put16(buf + 8, 1234);
        put16(buf + 10, 7);
        put32(buf + 12, 100);
        put32(buf + 16, (uint32_t)-200);
        put32(buf + 20, 950);
        put32(buf + 24, 90);
        put32(buf + 28, (uint32_t)-190);
        put32(buf + 32, 940);
        buf[36] = 1;
        put16(buf + 38, test_crc16(buf, 38));
        /* The migration clears the "last saved" snapshot, so the
         * normal save discipline re-saves it as v4 at the next
         * opportunity. Prove the mechanism, not a coincidence:
         * first snapshot a v4 record with EXACTLY the migrated
         * values (same fields, ID 0), so should_save() after the
         * migration can only be true because the snapshot was
         * cleared — every field comparison would otherwise be
         * false. */
        {
            collar_store_t snap;
            flash_store_defaults(&snap);
            snap.vbat_cal_offset_mv = -15;
            snap.sequence = 1234;
            snap.boot_count = 7;
            snap.gravity_mean_mg[0] = 100;
            snap.gravity_mean_mg[1] = -200;
            snap.gravity_mean_mg[2] = 950;
            snap.gravity_median_mg[0] = 90;
            snap.gravity_median_mg[1] = -190;
            snap.gravity_median_mg[2] = 940;
            snap.low_battery = 1;
            snap.collar_id = 0;
            CHECK(flash_store_save(&snap) == 0,
                  "snapshot a v4 record with the migrated values");
            CHECK(flash_store_load(&out) == 0,
                  "load the snapshot record");
            flash_store_note_saved(&out, 10);
            CHECK(!flash_store_should_save(&out, 10),
                  "snapshot record: no save due before migration");
        }
        CHECK(hal_snv_write(FLASH_STORE_SNV_ID, sizeof(buf), buf) == 0,
              "write a v3 record");
        rc = flash_store_load(&out);
        CHECK(rc == 0, "v3 record load rc=%d (want 0: migrated)", rc);
        CHECK(out.vbat_cal_offset_mv == -15 && out.sequence == 1234
              && out.boot_count == 7 && out.gravity_mean_mg[0] == 100
              && out.gravity_mean_mg[1] == -200
              && out.gravity_mean_mg[2] == 950
              && out.gravity_median_mg[0] == 90
              && out.gravity_median_mg[1] == -190
              && out.gravity_median_mg[2] == 940 && out.low_battery == 1
              && out.collar_id == 0,
              "v3 migration: all fields copied, collar_id 0 (unset)");
        CHECK(flash_store_should_save(&out, 10),
              "migrated record wants a re-save (snapshot cleared)");
        CHECK(flash_store_save(&out) == 0, "re-save migrated record");
        flash_store_note_saved(&out, 10);
        rc = flash_store_load(&out);
        CHECK(rc == 0 && out.sequence == 1234 && out.boot_count == 7
              && out.collar_id == 0,
              "re-saved record loads as v4 (seq 1234, boot 7, id 0)");
        CHECK(!flash_store_should_save(&out, 10),
              "after the v4 re-save, no save is due");
    }

    /* ---- a v4 record still loads after the v1/v2/v3 tests ---- */
    st.vbat_cal_offset_mv = 5;
    st.sequence = 99;
    st.boot_count = 3;
    st.gravity_mean_mg[0] = 1;
    st.gravity_mean_mg[1] = 2;
    st.gravity_mean_mg[2] = 3;
    st.gravity_median_mg[0] = 4;
    st.gravity_median_mg[1] = 5;
    st.gravity_median_mg[2] = 6;
    st.low_battery = 0;
    st.collar_id = 300;
    CHECK(flash_store_save(&st) == 0, "re-save v4");
    rc = flash_store_load(&out);
    CHECK(rc == 0 && out.sequence == 99 && out.boot_count == 3
          && out.gravity_mean_mg[2] == 3
          && out.gravity_median_mg[2] == 6
          && out.collar_id == 300,
          "v4 record loads after v1/v2/v3 tests (id 300)");
    /* ---- pre-write gates: flash_store_save_checked (fw-3, audit #2) ---- */
    {
        collar_store_t g;
        flash_store_defaults(&g);
        g.sequence = 42;
        g.boot_count = 1;
        /* Happy path: plenty of free space, fresh rail healthy. */
        rc = flash_store_save_checked(&g, 4096, 3600, true);
        CHECK(rc == 0, "save_checked happy path rc=%d (want 0)", rc);
        /* GC gate: free < record(44) + 32 = 76 -> defer -4, NO write.
         * Prove no write happened: corrupt the SNV slot marker by
         * checking the stored sequence is still 42 after a deferred
         * attempt with a different sequence. */
        g.sequence = 43;
        rc = flash_store_save_checked(&g, 75, 3600, true);
        CHECK(rc == -4, "free=75 defers rc=%d (want -4)", rc);
        rc = flash_store_load(&out);
        CHECK(rc == 0 && out.sequence == 42,
              "deferred (GC) save wrote nothing (seq still 42, got %u)",
              out.sequence);
        /* Boundary: free == 76 is exactly enough — no GC trigger. */
        rc = flash_store_save_checked(&g, 76, 3600, true);
        CHECK(rc == 0, "free=76 saves rc=%d (want 0)", rc);
        /* Fresh-sample gate: rail 3329 (below the 3330 latch set
         * point) defers even when the latch is set -> -5. */
        g.sequence = 44;
        rc = flash_store_save_checked(&g, 4096, 3329, true);
        CHECK(rc == -5, "fresh 3329 defers rc=%d (want -5)", rc);
        rc = flash_store_load(&out);
        CHECK(rc == 0 && out.sequence == 43,
              "deferred (rail) save wrote nothing (seq still 43)");
        /* Boundary: fresh == 3330 saves. */
        rc = flash_store_save_checked(&g, 4096, 3330, true);
        CHECK(rc == 0, "fresh=3330 saves rc=%d (want 0)", rc);
        /* Latch gate: latch clear defers -> -6 even on a healthy
         * fresh sample (the fresh sample alone is not the latch). */
        g.sequence = 45;
        rc = flash_store_save_checked(&g, 4096, 3600, false);
        CHECK(rc == -6, "latch clear defers rc=%d (want -6)", rc);
        rc = flash_store_load(&out);
        CHECK(rc == 0 && out.sequence == 44,
              "deferred (latch) save wrote nothing (seq still 44)");
        /* Deferral is NOT a loss: should_save() stays true after a
         * defer (no note_saved), so the app retries on a later tick.
         * (Sequence alone is not a save trigger — use a mean move.) */
        flash_store_note_saved(&out, 0);  /* snapshot = seq 44 */
        g.sequence = 45;
        g.gravity_mean_mg[0] = out.gravity_mean_mg[0] + 21;
        CHECK(flash_store_should_save(&g, 1),
              "unsaved change still wants a save after a defer");
        rc = flash_store_save_checked(&g, 4096, 3600, true);
        CHECK(rc == 0, "retry after defer saves rc=%d", rc);
        flash_store_note_saved(&g, 1);
        CHECK(!flash_store_should_save(&g, 1),
              "after a successful retry, no save is due");
    }

    if (failures == 0) printf("RESULT: PASS — flash_store (v4)\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
