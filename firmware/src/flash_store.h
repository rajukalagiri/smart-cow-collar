/* flash_store.h — persistence for config/counters ONLY, never a data log.
 *
 * Stored: VBAT calibration offset, advert sequence counter, boot
 * counter, 24 h gravity mean, gravity median estimate, low-battery
 * flag, collar ID (v4). One small record, written rarely.
 *
 * Backend: the SDK SNV API via hal_snv_read/write (hal_phy6252.h).
 * SNV item ID 0x80 (record) — VERIFIED SAFE in fix round v4.4-fw-3
 * (audit #6): SDK bcomdef.h:175-190 documents every BLE stack NV
 * range (IRK 0x02, CSRK 0x03, SIGNCOUNTER 0x04, GAP Bond 0x20-0x5f,
 * GATT config 0x70-0x79); 0x80 is above them all, no customer range
 * is documented in this SDK, and osal_snv.c has no ID range checks.
 * See docs/SDK_NOTES.md.
 * The record carries a magic + version + CRC so a blank/corrupt SNV
 * slot — or a record from an older firmware version — is detected and
 * defaults are used instead of garbage.
 *
 * RECORD VERSIONS (fix #6, fix #3; v4 in fix round v4.4-fw-4): version
 * 4 is current. A version 1 record (the v4.4-fw-1 layout:
 * standing_ref_mg, no boot_count) and a version 2 record (mean, no
 * median) are REJECTED by flash_store_load() and defaults are used —
 * the v1 standing reference is meaningless under the new gravity-mean
 * design, and a v2 record has no median, so reusing it would restart
 * the median warm-up from the mean on every boot. A version 3 record
 * is MIGRATED, not rejected: v3 and v4 share the same field prefix,
 * so the loader reads the 40-byte v3 record, verifies its CRC, copies
 * every field, sets collar_id = 0 ("unset" — a v3 collar never had an
 * ID), and marks the record unsaved so the normal save discipline
 * re-saves it as v4 at the next opportunity. Neither v1/v2/v3 was
 * ever flashed to a collar (all host-only so far), so the migration
 * costs nothing on hardware — it exists so a bench unit flashed
 * with fw-3 does not lose its calibration when it is re-flashed
 * with fw-4.
 *
 * WHY THE MEDIAN IS PERSISTED (fix #3): the median estimate is the
 * tilt reference. It is a slowly-varying calibration constant like
 * the mean, and it converges from the mean seed over ~40 min — but
 * only on the FIRST boot. If it were not persisted, EVERY boot
 * (battery change, reed reset, watchdog reset) would redo the
 * ~40 min warm-up with a degraded (mean-based) tilt. Persisting it
 * makes every boot resume the converged value; the estimator then
 * only tracks slow drift.
 *
 * WRITE DISCIPLINE (README §3.3, enforced by the APP, not here):
 * flash_store_save() must only be called when guard_flash_allowed()
 * (flash latch set, >= 3.33 V seen), and the app must keep the SNV
 * write inside a <= 2 ms chunk with >= 50 ms sleep around it. This
 * file does not enforce the guard — it cannot see it — so a caller
 * that skips the check can brown the collar out on a cold cell. The
 * save is a single SNV item (one short write); a full erase/write
 * cycle is the SNV layer's business, not the app's.
 *
 * FIX ROUND v4.4-fw-3 (audit #2): the <= 2 ms chunking is NOT
 * implementable through this SDK — osal_snv_write() is one atomic
 * call and the GC it triggers inline cannot be chunked (see
 * flash_store_save_checked() in flash_store.c for the evidence).
 * What IS implemented is the pre-write gate: before every save the
 * app queries hal_fs_get_free_size() and takes a FRESH VBAT sample,
 * and flash_store_save_checked() refuses/defers the save when the
 * write would trigger GC (free < record_len + 32) or the fresh rail
 * is below 3.33 V. A deferred save is retried on a later tick —
 * the caller must NOT call note_saved() on a defer, so
 * should_save() stays true. See flash_store_save_checked().
 *
 * WHEN TO SAVE (fix #6 — the per-minute write is gone): the app calls
 * flash_store_should_save() at each minute boundary and saves only
 * when it returns true:
 *   - boot_count changed since the last save (i.e. this boot), OR
 *   - low_battery flag changed since the last save, OR
 *   - collar_id changed since the last save (v4; the factory ID set
 *     saves directly, this is the belt-and-braces trigger), OR
 *   - any gravity-mean component moved > 20 mg since the last save, OR
 *   - any gravity-median component moved > 20 mg since the last save, OR
 *   - 256 minutes elapsed since the last save.
 * After a successful save the app calls flash_store_note_saved().
 * The "last saved" snapshot lives in this file (set by load, updated
 * by note_saved). There is NO per-minute write: a collar that sits
 * still with a healthy battery writes at most once per 256 minutes.
 */
#ifndef FLASH_STORE_H
#define FLASH_STORE_H

#include <stdint.h>
#include <stdbool.h>
#include "collar.h"

#define FLASH_STORE_SNV_ID 0x80

/* Record length in bytes (44: see store_record_t in flash_store.c).
 * The inline-GC trigger in osal_snv.c is free_size < len + 32, so
 * the pre-write gate is free_size >= FLASH_STORE_RECORD_LEN + 32. */
#define FLASH_STORE_RECORD_LEN 44

/* Record version. Bump on any layout change; the loader rejects any
 * other version (see the header comment) — except v3, which is
 * MIGRATED to v4 (collar_id = 0, "unset"). */
#define FLASH_STORE_VERSION 4

/* Previous record length (v3), for the migration read in
 * flash_store_load(). A v3 record is 40 bytes; the v4 record is 44
 * bytes — the same 40 bytes with the 2-byte collar ID inserted at
 * 38-39 and a 2-byte reserved at 40-41 before the CRC at 42. */
#define FLASH_STORE_RECORD_LEN_V3 40

/* Save triggers (fix #6). */
#define FLASH_STORE_MEAN_MOVE_MG  20   /* gravity-mean move to save */
#define FLASH_STORE_MEDIAN_MOVE_MG 20  /* gravity-median move to save */
#define FLASH_STORE_PERIOD_MIN    256  /* forced save period, minutes */

/* What is persisted. All fields have safe defaults (see flash_store.c)
 * when no record exists yet or the stored record fails its checks.
 * collar_id (v4): the fixed per-device ID set at the factory
 * (gateway plan §2.3, Raju 2026-12-03). 0 = "unset" — a collar that
 * has never been assigned an ID still advertises, with ID 0, and the
 * gateway/Pi treat 0 as "unassigned". Valid factory IDs are 1..300;
 * the factory command rejects anything else (see factory_cal.h).
 * The ID is a property of the DEVICE, not the cow: the collar-ID to
 * cow mapping lives on the Pi / in the dairy app and is changed
 * there when a collar moves — the collar is never re-flashed for a
 * reassignment. */
typedef struct {
    int32_t  vbat_cal_offset_mv;  /* per-unit bench cal at 3.30 V */
    uint16_t sequence;            /* advert sequence counter */
    uint16_t boot_count;          /* boots since first flash (v2) */
    int32_t  gravity_mean_mg[3];  /* 24 h running gravity mean (v2) */
    int32_t  gravity_median_mg[3];/* stochastic median estimate (v3) */
    uint8_t  low_battery;         /* last known low-battery flag */
    uint16_t collar_id;           /* fixed per-device ID, 0 = unset (v4) */
} collar_store_t;

/* Load the record. Returns 0 and fills *out (defaults if no valid
 * record exists — NOT an error), or <0 on a backend error (also fills
 * defaults, so the collar can still run). A record with the wrong
 * magic or version (e.g. a v1/v2 record) returns -2 and defaults stand.
 * A v3 record is MIGRATED (fields copied, collar_id = 0) and returns 0;
 * the migrated record is marked unsaved so the normal save discipline
 * re-saves it as v4. Loading snapshots the record as "last saved"
 * (minute 0) — except after a migration, where the snapshot is
 * deliberately left clear so should_save() stays true until the
 * v4 re-save happens.
 * Loading snapshots the record as "last saved" (minute 0). */
int flash_store_load(collar_store_t *out);
/* Save the record. Returns 0 on success, <0 on backend error.
 * CALLER MUST CHECK guard_flash_allowed() FIRST, and SHOULD CHECK
 * flash_store_should_save() FIRST. Does NOT update the "last saved"
 * snapshot — call flash_store_note_saved() after a successful save. */
int flash_store_save(const collar_store_t *in);
/* Save with the pre-write gates (fix round v4.4-fw-3, audit #2).
 * `free_size` is the FS free space from hal_fs_free_size();
 * `fresh_vbat_mv` is a VBAT sample taken IMMEDIATELY before the
 * write (not the latched guard reading); `flash_allowed` is
 * guard_flash_allowed(). Returns 0 on a successful save (caller
 * must then call flash_store_note_saved()), or a DEFER code and
 * NO write happened: -4 free space would trigger inline GC,
 * -5 fresh rail < 3330 mV, -6 guard flash latch clear, -1 NULL
 * record. On a defer the caller must NOT call note_saved() — the
 * record stays "unsaved" and should_save() keeps returning true,
 * so the app retries on a later tick/minute. Pure logic;
 * host-testable (the HAL calls stay in the app). */
int flash_store_save_checked(const collar_store_t *in,
                             uint32_t free_size,
                             int32_t fresh_vbat_mv,
                             bool flash_allowed);

/* True when the record should be saved now (see the header comment).
 * `now_minutes` is minutes since boot (hal_now_ms() / 60000,
 * wrap-safe unsigned difference). Pure logic; host-testable. */
bool flash_store_should_save(const collar_store_t *cur,
                             uint32_t now_minutes);
/* Record that `cur` was saved at `now_minutes` (updates the "last
 * saved" snapshot used by flash_store_should_save()). */
void flash_store_note_saved(const collar_store_t *cur,
                            uint32_t now_minutes);

/* Defaults for a first boot / corrupt record. */
void flash_store_defaults(collar_store_t *out);

#endif /* FLASH_STORE_H */
