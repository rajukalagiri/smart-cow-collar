/* guard.h — battery guard state machine (pure logic, no hardware calls).
 *
 * Thresholds on the RESTING VBAT reading (README §3.3 / collar.h):
 *   >= 3.30 V : NORMAL      — radio on.
 *   <  3.30 V : LOW         — low-battery flag set, NO flash writes.
 *   <  3.05 V : RADIO_OFF   — radio off, deep sleep, re-check every 60 s.
 *   Resume above 3.10 V (50 mV hysteresis): RADIO_OFF -> LOW, and
 *   LOW -> NORMAL only above 3.30 V.
 *
 * Fix #7 (review B8): DOWN transitions need TWO consecutive samples
 * below the threshold for the same target (a single sample can be a
 * load transient); UP transitions need ONE sample. The flash-write
 * permission is a separate latch with +30 mV hysteresis: it SETS at
 * >= 3.33 V and CLEARS at < 3.30 V (GUARD_V_FLASH_ON/OFF_MV), so a
 * cell hovering at the threshold cannot flap flash writes. The latch
 * starts CLEAR: no flash write happens before a judged sample
 * >= 3.33 V. guard_flash_allowed() reports the latch, NOT the state.
 *
 * Honest limit (v4.4-sim §4.3): the guard samples the RESTING voltage,
 * so it cannot see the in-pulse sag during a TX (a cold cell can sag
 * below 2.90 V while the guard reads healthy). C8 + chunked writes
 * narrow that exposure; they do not remove it. T3 bench is the evidence.
 * The guard is a last-resort protector, not an early warning: on the
 * ER14505 discharge curve the 3.30 V flag trips only after ~87% DoD.
 *
 * FIX ROUND v4.4-fw-3 (audit #3): the guard NO LONGER depends on
 * catching one sample at a precise instant after a TX — the GAP-role
 * callback table has no adv-end callback (broadcaster.h: only
 * pfnStateChange / pfnRssiRead), so a single-sample design can be
 * fooled by phase lock (advert interval = tick = 10 s, so a guard
 * sample can land at the same offset after every advert). (v4.5-fw-1
 * correction: the LINK-LAYER API does have one —
 * LL_EXT_AdvEventNotice, ll.h:2160-2178 — and fw-1 wires it up as an
 * accuracy improvement; the median window below stays primary.) Instead the
 * app takes GUARD_WINDOW_SAMPLES sub-samples spaced
 * GUARD_WINDOW_SPACING_MS apart inside the 10 s window and the guard
 * judges their MEDIAN (guard_window_add/judge below): one post-TX
 * dip cannot move a median of 3, and the spacing breaks the phase
 * lock. The 2-consecutive-window rule for DOWN transitions is the
 * second layer. In the Safer build the TPS3839 supervisor (P34,
 * falling-edge interrupt latch — the app registers it, the guard
 * reads the sticky flag via guard_sup_out_low()) is the PRIMARY
 * brown-out detector: it sees the real VDD dip during a TX, which
 * the ADC never can; the ADC median is the slow confirmation.
 * Residual risk (honest): the median is still fooled if 2 of 3
 * sub-samples land post-TX (unlikely with 3 s spacing against a
 * 10 s advert period, and the supervisor catches a real dip in the
 * Safer build); in Cheapest there is no supervisor, so a cold cell
 * can still sag under TX while the resting median reads healthy —
 * T3 bench is the evidence for both variants.
 *
 * The app feeds samples; the guard only decides. The app must:
 *   - ignore (not pass) samples taken within 150 ms after a TX — or pass
 *     tx_recent=true and the guard drops them itself;
 *   - in RADIO_OFF, call guard_sample_mv() at most once per 60 s
 *     (guard_next_recheck_ms() tells it when);
 *   - check guard_flash_allowed() before every flash write, and keep
 *     each write to <=2 ms chunks with >=50 ms sleep between chunks
 *     (guard_flash_chunk_ok() is the policy predicate; the app enforces
 *     the chunking).
 */
#ifndef GUARD_H
#define GUARD_H

#include <stdint.h>
#include <stdbool.h>
#include "collar.h"

typedef enum {
    GUARD_NORMAL = 0,    /* >= 3.30 V: everything allowed */
    GUARD_LOW,           /* < 3.30 V: low-battery flag, no flash writes */
    GUARD_RADIO_OFF      /* < 3.05 V: radio off, deep sleep, 60 s re-check */
} guard_state_t;

/* One per-unit bench calibration at 3.30 V (divider +-0.5% = +-18 mV
 * plus ADC gain error). The app adds this offset to the raw reading
 * before passing it to guard_sample_mv(); the guard itself works in
 * calibrated millivolts. Stored in flash by flash_store.c. */
void guard_init(int32_t cal_offset_mv);

/* Replace ONLY the calibration offset (fix #7 factory CAL path).
 * Unlike guard_init() this does NOT reset the state machine, the
 * streak, or the flash latch — a bench CAL must not disturb a
 * running guard. The app calls this after a successful CAL, then
 * persists the new offset in flash_store. */
void guard_set_cal_offset(int32_t cal_offset_mv);
/* Current calibration offset (mV), for VER reporting / tests. */
int32_t guard_cal_offset_mv(void);

/* Feed one resting VBAT sample (calibrated mV). `tx_recent` = true if
 * the sample was taken within GUARD_IGNORE_AFTER_TX_MS (150 ms) after a
 * TX — the sample is dropped (the rail is still recovering; sim §4.3:
 * at 50 ms only ~80% recovered on a cold cell). In RADIO_OFF, samples
 * are accepted only when now_ms is at/after the 60 s re-check time;
 * earlier calls are ignored. */
void guard_sample_mv(int32_t vbat_mv, uint32_t now_ms, bool tx_recent);

/* Next time (ms clock) a re-check sample is due while RADIO_OFF.
 * In other states returns 0 (sample whenever the app's normal cadence
 * says so — once per advert is the design cadence). */
uint32_t guard_next_recheck_ms(void);

/* Multi-sample guard window (fix round v4.4-fw-3, audit #3).
 * The app collects up to GUARD_WINDOW_SAMPLES resting sub-samples
 * per 10 s window (spaced GUARD_WINDOW_SPACING_MS apart) and the
 * guard judges their MEDIAN — a single post-TX dip cannot move it.
 *   guard_window_reset(): start a new window (app: at the tick).
 *   guard_window_add(v, now, tx_recent): add one sub-sample; a
 *     tx_recent sample is DROPPED and does not count. Returns true
 *     when the window is full (GUARD_WINDOW_SAMPLES collected).
 *   guard_window_count(): sub-samples collected so far.
 *   guard_window_judge(now): feed the window's median (3 samples),
 *     or the single value (1 sample), or the LOWER of two (2
 *     samples — conservative for a battery protector), into
 *     guard_sample_mv() with tx_recent=false, then reset the
 *     window. No-op on an empty window. The 2-consecutive rule in
 *     guard_sample_mv() still applies to judged windows. */
#define GUARD_WINDOW_SAMPLES 3
#define GUARD_WINDOW_SPACING_MS 3000u
void guard_window_reset(void);
bool guard_window_add(int32_t vbat_mv, uint32_t now_ms, bool tx_recent);
uint8_t guard_window_count(void);
void guard_window_judge(uint32_t now_ms);

guard_state_t guard_state(void);
bool guard_flash_allowed(void);   /* flash latch (fix #7), NOT the state */
bool guard_radio_allowed(void);   /* NORMAL or LOW */
bool guard_low_battery(void);     /* LOW or RADIO_OFF */
/* Flash-write policy: the latch must be set (>= 3.33 V seen), writes
 * in <= 2 ms chunks with >= 50 ms sleep between chunks. The app
 * enforces the chunking; this returns false whenever a write must
 * not start (or continue). */
bool guard_flash_chunk_ok(void);

/* Safer variant only (COLLAR_VARIANT_SAFER, U6 TPS3839 fitted):
 * SUP_OUT (P34) LOW means VDD fell below ~2.93 V. A LOW within 150 ms
 * of a TX is a BATTERY-HEALTH FLAG, not a reset — the cold cell sagged
 * under the TX load. A LOW at any other time is a genuine brown-out:
 * force RADIO_OFF immediately, with the 60 s re-check clock starting
 * at `now_ms` (fix round v4.4-fw-3: the old code left the re-check
 * clock at 0, so the first post-trip sample only armed the timer
 * and recovery cost an extra minute). Returns true if the flag was
 * set (or the state was forced); the flag latches until
 * guard_sup_flag_clear() and is reported by guard_sup_flag(). In
 * Cheapest (no U6) these are no-ops returning false. */
bool guard_sup_out_low(bool within_50ms_of_tx, uint32_t now_ms);
bool guard_sup_flag(void);
void guard_sup_flag_clear(void);

/* For tests / diagnostics: last accepted sample (calibrated mV). */
int32_t guard_last_sample_mv(void);

#endif /* GUARD_H */
