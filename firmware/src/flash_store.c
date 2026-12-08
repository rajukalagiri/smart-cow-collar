/* flash_store.c — one SNV record for config/counters. See flash_store.h
 * for the write discipline and the save triggers (fix #6: no
 * per-minute write).
 *
 * GC note (fix #6, verified in the SDK): osal_snv_write() triggers
 * hal_fs_garbage_collect() inline, automatically, when the free space
 * is below len + 32 (osal_snv.c) — there is NO explicit GC call for
 * the app to make, and the GC is a full multi-sector copy + sector
 * erases that cannot be chunked to <= 2 ms via the SDK API. The
 * mitigation is the save discipline itself: saves are rare (boot,
 * >20 mg mean move, flag change, or every 256 min) and gated on the
 * flash latch (>= 3.33 V seen), so a GC — if it ever runs — runs on a
 * healthy rail. See docs/SDK_NOTES.md.
 */
#include "flash_store.h"
#include "hal_phy6252.h"
#include "collar_cal.h"  /* G24_C default gravity (fix round v4.4-fw-3, N3) */
#include <string.h>
#include <stddef.h>

#define FLASH_STORE_MAGIC 0x434F4C4Cu  /* 'COLA' */

typedef struct {
    uint32_t magic;
    uint16_t version;      /* FLASH_STORE_VERSION (4) */
    int16_t  vbat_cal_offset_mv;
    uint16_t sequence;
    uint16_t boot_count;
    int32_t  gravity_mean_mg[3];
    int32_t  gravity_median_mg[3];
    uint8_t  low_battery;
    uint8_t  reserved;
    uint16_t collar_id;   /* fixed per-device ID, 0 = unset (v4) */
    uint16_t reserved2;   /* explicit pad: the struct holds int32
                           * members, so its alignment is 4 and a
                           * 42-byte layout would silently pad to 44
                           * (2 indeterminate tail bytes on flash).
                           * The v4 record is 44 bytes, no padding. */
    uint16_t crc;          /* CRC-16/CCITT over everything before it */
} store_record_t;

/* Layout check: 4+2+2+2+2+12+12+1+1+2+2+2 = 44 bytes, no padding
 * surprises. The v3 prefix (first 38 bytes: everything up to and
 * including `reserved`) is byte-identical to the v3 record, which
 * is what makes the v3 migration a plain field copy. The v4 record
 * is the v3 40 bytes with the 2-byte collar ID inserted at 38-39
 * and a 2-byte reserved at 40-41 before the CRC at 42. */
_Static_assert(sizeof(store_record_t) == 44,
               "store_record_t must be 44 bytes");

/* v3 record layout (40 bytes) for the migration read in
 * flash_store_load(). Same prefix as v4; CRC at offset 38. */
#define V3_RECORD_LEN 40
#define V3_CRC_OFF    38

static uint16_t crc16_ccitt(const uint8_t *p, size_t len)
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

/* "Last saved" snapshot for flash_store_should_save(). */
static collar_store_t s_last_saved;
static uint32_t s_last_save_minutes = 0;
static bool s_have_last_saved = false;

void flash_store_defaults(collar_store_t *out)
{
    if (out == NULL) return;
    out->vbat_cal_offset_mv = 0;
    out->sequence = 0;
    out->boot_count = 0;
    /* Gravity defaults seeded with G24_C (fix round v4.4-fw-3, N3):
     * (-68, 709, 449) mg — the pooled neck-mount mean from
     * collar_cal.h — instead of (0, 0, 1000). The old default is a
     * poor neck-mount prior (G24_C is mostly +Y); on a cold start
     * it cost most of the first day's rumination recall (Grok
     * re-review: 46% rumination, 0% worst 5% on 300 virtual cows).
     * The running mean/median still converge from here, but they
     * start ~40x closer to a real neck mount. */
    out->gravity_mean_mg[0] = G24_C_MG_X;
    out->gravity_mean_mg[1] = G24_C_MG_Y;
    out->gravity_mean_mg[2] = G24_C_MG_Z;
    out->gravity_median_mg[0] = G24_C_MG_X;
    out->gravity_median_mg[1] = G24_C_MG_Y;
    out->gravity_median_mg[2] = G24_C_MG_Z;
    out->low_battery = 0;
    out->collar_id = 0;  /* unset: no factory ID assigned yet (v4) */
}

/* Little-endian field readers for the v3 migration (the v3 record
 * is read as raw bytes — it has no struct in this version). */
static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static int32_t rd32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8)
                     | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

/* Copy the v3 fields out of a verified v3 record buffer into *out.
 * collar_id is set to 0 ("unset") — a v3 collar never had an ID. */
static void migrate_v3_record(const uint8_t *b, collar_store_t *out)
{
    out->vbat_cal_offset_mv = (int16_t)rd16(b + 6);
    out->sequence = rd16(b + 8);
    out->boot_count = rd16(b + 10);
    out->gravity_mean_mg[0] = rd32(b + 12);
    out->gravity_mean_mg[1] = rd32(b + 16);
    out->gravity_mean_mg[2] = rd32(b + 20);
    out->gravity_median_mg[0] = rd32(b + 24);
    out->gravity_median_mg[1] = rd32(b + 28);
    out->gravity_median_mg[2] = rd32(b + 32);
    out->low_battery = b[36];
    out->collar_id = 0;
}

int flash_store_load(collar_store_t *out)
{
    store_record_t rec;
    if (out == NULL) return -1;
    flash_store_defaults(out);
    if (hal_snv_read(FLASH_STORE_SNV_ID, sizeof(rec), &rec) != 0) {
        /* Not a v4 record (or no record at all). Try a v3 record:
         * the 40-byte read succeeds where the 42-byte one cannot,
         * because the stub (and the SDK) refuse a read longer than
         * the stored item. A blank slot fails both reads -> -1. */
        uint8_t v3[V3_RECORD_LEN];
        uint16_t v3_crc;
        if (hal_snv_read(FLASH_STORE_SNV_ID, sizeof(v3), v3) != 0)
            return -1;  /* no record yet (or backend error) */
        if (rd32(v3 + 0) != (int32_t)FLASH_STORE_MAGIC
            || rd16(v3 + 4) != 3)
            return -2;  /* wrong magic/version (incl. v1/v2 records) */
        v3_crc = rd16(v3 + V3_CRC_OFF);
        if (v3_crc != crc16_ccitt(v3, V3_CRC_OFF))
            return -3;  /* corrupt v3 record — defaults stand */
        /* MIGRATE v3 -> v4: fields copied, collar_id = 0 (unset).
         * The record is NOT snapshotted as "last saved" (see the
         * explicit clear below), so flash_store_should_save()
         * returns true and the normal save discipline re-saves the
         * record as v4 at the next opportunity (under the guard
         * gate, like any other save). Returns 0 — the migrated
         * values are live in *out. */
        migrate_v3_record(v3, out);
        /* The snapshot is explicitly cleared: the record on flash
         * is still v3, so no snapshot may claim it as saved. (At
         * boot the statics start clear anyway; the explicit clear
         * makes the intent hold even if a snapshot already exists
         * — e.g. a bench unit re-flashed mid-run.) */
        s_have_last_saved = false;
        return 0;
    }
    if (rec.magic != FLASH_STORE_MAGIC
        || rec.version != FLASH_STORE_VERSION)
        return -2;  /* wrong magic/version (incl. v1/v2 records) */
    if (rec.crc != crc16_ccitt((const uint8_t *)&rec,
                               offsetof(store_record_t, crc)))
        return -3;  /* corrupt — defaults stand */
    out->vbat_cal_offset_mv = rec.vbat_cal_offset_mv;
    out->sequence = rec.sequence;
    out->boot_count = rec.boot_count;
    out->gravity_mean_mg[0] = rec.gravity_mean_mg[0];
    out->gravity_mean_mg[1] = rec.gravity_mean_mg[1];
    out->gravity_mean_mg[2] = rec.gravity_mean_mg[2];
    out->gravity_median_mg[0] = rec.gravity_median_mg[0];
    out->gravity_median_mg[1] = rec.gravity_median_mg[1];
    out->gravity_median_mg[2] = rec.gravity_median_mg[2];
    out->low_battery = rec.low_battery;
    out->collar_id = rec.collar_id;
    /* Snapshot as "last saved" (minute 0 = boot). */
    s_last_saved = *out;
    s_last_save_minutes = 0;
    s_have_last_saved = true;
    return 0;
}

int flash_store_save(const collar_store_t *in)
{
    store_record_t rec;
    if (in == NULL) return -1;
    memset(&rec, 0, sizeof(rec));
    rec.magic = FLASH_STORE_MAGIC;
    rec.version = FLASH_STORE_VERSION;
    rec.vbat_cal_offset_mv = (int16_t)in->vbat_cal_offset_mv;
    rec.sequence = in->sequence;
    rec.boot_count = in->boot_count;
    rec.gravity_mean_mg[0] = in->gravity_mean_mg[0];
    rec.gravity_mean_mg[1] = in->gravity_mean_mg[1];
    rec.gravity_mean_mg[2] = in->gravity_mean_mg[2];
    rec.gravity_median_mg[0] = in->gravity_median_mg[0];
    rec.gravity_median_mg[1] = in->gravity_median_mg[1];
    rec.gravity_median_mg[2] = in->gravity_median_mg[2];
    rec.low_battery = in->low_battery;
    rec.collar_id = in->collar_id;
    rec.crc = crc16_ccitt((const uint8_t *)&rec,
                          offsetof(store_record_t, crc));
    /* Single SNV write. Caller MUST have checked guard_flash_allowed()
     * and flash_store_should_save(); the write itself is short, but
     * on a cold cell even a short write dips the rail — the guard
     * latch is what makes this safe. Does NOT update the snapshot;
     * call flash_store_note_saved() after a successful save.
     * PREFER flash_store_save_checked() (fix round v4.4-fw-3): it
     * runs the free-space + fresh-sample gates before this write. */
    return hal_snv_write(FLASH_STORE_SNV_ID, sizeof(rec), &rec);
}

/* Pre-write gates (fix round v4.4-fw-3, audit #2). The caller
 * supplies the free FS space (from hal_fs_free_size()) and a FRESH
 * VBAT sample taken immediately before the write (not the latched
 * guard reading): the guard latch can be minutes old, and the rail
 * is what the write will actually dip.
 *   - free_size < record_len + 32  -> -4 (DEFER: the write would
 *     trigger inline GC inside osal_snv_write(), osal_snv.c:108-118;
 *     GC is a multi-sector copy + erases that cannot be chunked
 *     to <= 2 ms via the SDK API — see the chunking note below).
 *   - fresh_vbat_mv < 3330         -> -5 (DEFER: rail below the
 *     flash-latch set point; the latch itself may still be set from
 *     an earlier healthy sample, so the fresh sample is the real
 *     gate here).
 *   - flash_allowed == false       -> -6 (DEFER: guard latch clear).
 * On success (0) the record is written and the caller must call
 * flash_store_note_saved(). On DEFER the record is NOT lost: the
 * caller must NOT call note_saved(), so flash_store_should_save()
 * stays true and the app retries on a later tick/minute when the
 * gates pass. That is the deferral policy — a deferred save is
 * retried, never dropped.
 * CHUNKING (honest statement): chunking the SNV write to <= 2 ms
 * chunks with >= 50 ms sleeps is NOT implemented and is NOT
 * possible through this SDK: osal_snv_write() is a single atomic
 * call (fs.h has no chunked-write API), and the GC it may trigger
 * inline is a full multi-sector copy + sector erases inside that
 * same call. The mitigation is this pre-write gate (never start a
 * write that would trigger GC, never write on a rail below
 * 3.33 V) + the rare-write discipline. Only a hardware measurement
 * of the worst-case SNV+GC duration/current (bench T2/T3) can
 * close the residual risk. */
int flash_store_save_checked(const collar_store_t *in,
                             uint32_t free_size,
                             int32_t fresh_vbat_mv,
                             bool flash_allowed)
{
    if (in == NULL) return -1;
    if (!flash_allowed) return -6;
    if (fresh_vbat_mv < GUARD_V_FLASH_ON_MV) return -5;
    if (free_size < FLASH_STORE_RECORD_LEN + 32u) return -4;
    return flash_store_save(in);
}

bool flash_store_should_save(const collar_store_t *cur,
                             uint32_t now_minutes)
{
    if (cur == NULL) return false;
    if (!s_have_last_saved) return true;  /* nothing saved yet */
    /* Boot count changed (this boot) — always save once the guard
     * allows, so the new boot_count and the +10080 boot sequence
     * persist (fix round v4.5-fw-1: was "+1440", stale since fw-3;
     * the sequence itself is also mirrored in RAM, retain_seq.c). */
    if (cur->boot_count != s_last_saved.boot_count) return true;
    if (cur->low_battery != s_last_saved.low_battery) return true;
    /* Collar ID changed (v4): the factory ID set saves directly,
     * but any other path that changes the ID must also persist it. */
    if (cur->collar_id != s_last_saved.collar_id) return true;
    for (int i = 0; i < 3; i++) {
        int32_t d = cur->gravity_mean_mg[i] - s_last_saved.gravity_mean_mg[i];
        if (d > FLASH_STORE_MEAN_MOVE_MG
            || d < -FLASH_STORE_MEAN_MOVE_MG)
            return true;
        d = cur->gravity_median_mg[i] - s_last_saved.gravity_median_mg[i];
        if (d > FLASH_STORE_MEDIAN_MOVE_MG
            || d < -FLASH_STORE_MEDIAN_MOVE_MG)
            return true;
    }
    /* Forced periodic save (wrap-safe unsigned difference). */
    if ((uint32_t)(now_minutes - s_last_save_minutes)
        >= FLASH_STORE_PERIOD_MIN)
        return true;
    return false;
}

void flash_store_note_saved(const collar_store_t *cur,
                            uint32_t now_minutes)
{
    if (cur == NULL) return;
    s_last_saved = *cur;
    s_last_save_minutes = now_minutes;
    s_have_last_saved = true;
}
