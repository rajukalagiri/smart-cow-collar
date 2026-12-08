/* guard.c — battery guard state machine. Pure logic; no hardware calls.
 * See guard.h for the threshold table and the honest limits.
 *
 * Fix #7 (review B8): DOWN transitions need TWO consecutive samples
 * below the threshold (one sample can be a load transient); UP
 * transitions need one sample. The flash-write permission is a
 * separate latch with +30 mV hysteresis (sets >= 3330 mV, clears
 * < 3300 mV), so it cannot flap at the threshold.
 */
#include "guard.h"

static guard_state_t s_state = GUARD_NORMAL;
static int32_t s_cal_offset_mv = 0;
static int32_t s_last_mv = 0;
static uint32_t s_last_check_ms = 0;   /* last accepted sample, RADIO_OFF */
static bool s_have_sample = false;
static bool s_sup_flag = false;
static bool s_flash_ok = false;        /* flash latch (fix #7) */
static uint8_t s_down_streak = 0;      /* consecutive sub-threshold */
static guard_state_t s_down_target = GUARD_NORMAL;  /* pending target */

/* Multi-sample guard window (fix round v4.4-fw-3, audit #3). */
static int32_t s_win[GUARD_WINDOW_SAMPLES];
static uint8_t s_win_n = 0;

void guard_window_reset(void)
{
    s_win_n = 0;
}

bool guard_window_add(int32_t vbat_mv, uint32_t now_ms, bool tx_recent)
{
    (void)now_ms;
    if (tx_recent) return false;  /* dropped: does not count */
    if (s_win_n >= GUARD_WINDOW_SAMPLES) return true;  /* already full */
    s_win[s_win_n++] = vbat_mv;
    return s_win_n >= GUARD_WINDOW_SAMPLES;
}

uint8_t guard_window_count(void)
{
    return s_win_n;
}

void guard_window_judge(uint32_t now_ms)
{
    int32_t v;
    if (s_win_n == 0) return;
    if (s_win_n == 1) {
        v = s_win[0];
    } else if (s_win_n == 2) {
        /* Two samples: judge the LOWER (conservative for a battery
         * protector — a low reading is never averaged away). */
        v = s_win[0] < s_win[1] ? s_win[0] : s_win[1];
    } else {
        /* Three samples: median — one post-TX dip cannot move it. */
        int32_t a = s_win[0], b = s_win[1], c = s_win[2];
        v = (a <= b)
            ? ((b <= c) ? b : ((a <= c) ? c : a))
            : ((a <= c) ? a : ((b <= c) ? c : b));
    }
    s_win_n = 0;
    guard_sample_mv(v, now_ms, false);
}

void guard_init(int32_t cal_offset_mv)
{
    s_cal_offset_mv = cal_offset_mv;
    s_state = GUARD_NORMAL;
    s_last_mv = 0;
    s_last_check_ms = 0;
    s_have_sample = false;
    s_sup_flag = false;
    s_flash_ok = false;  /* no flash until a sample >= 3330 mV */
    s_down_streak = 0;
    s_down_target = GUARD_NORMAL;
    s_win_n = 0;  /* no partial guard window survives a reset */
}

void guard_set_cal_offset(int32_t cal_offset_mv)
{
    /* Offset only — the state machine, streak and flash latch are
     * untouched (a bench CAL must not disturb a running guard). */
    s_cal_offset_mv = cal_offset_mv;
}

int32_t guard_cal_offset_mv(void)
{
    return s_cal_offset_mv;
}

void guard_sample_mv(int32_t vbat_mv, uint32_t now_ms, bool tx_recent)
{
    int32_t v;

    if (tx_recent) return;  /* rail still recovering — drop the sample */
    v = vbat_mv + s_cal_offset_mv;
    s_last_mv = v;

    if (s_state == GUARD_RADIO_OFF) {
        /* Re-check at most once per 60 s. The very first sample after
         * entering RADIO_OFF arms the timer instead of being judged:
         * the app's next call (60 s later) is the re-check. */
        if (!s_have_sample) {
            s_have_sample = true;
            s_last_check_ms = now_ms;
            return;
        }
        if ((uint32_t)(now_ms - s_last_check_ms)
                < (uint32_t)GUARD_RECHECK_SEC * 1000u)
            return;
        s_last_check_ms = now_ms;
    }
    s_have_sample = true;

    /* Flash latch (judged samples only): set >= 3330 mV, clear
     * < 3300 mV. Independent of the state — the state returns to
     * NORMAL at >= 3300 mV while the latch still waits for 3330 mV. */
    if (v >= GUARD_V_FLASH_ON_MV) s_flash_ok = true;
    else if (v < GUARD_V_FLASH_OFF_MV) s_flash_ok = false;

    switch (s_state) {
    case GUARD_NORMAL:
    case GUARD_LOW: {
        /* DOWN transitions need 2 consecutive samples below the
         * threshold for the SAME target. A sample below the OK
         * threshold but above RADIO_OFF counts toward LOW; a sample
         * below RADIO_OFF counts toward RADIO_OFF (the more severe
         * target resets the streak — a 3200 mV sample does not prove
         * the cell is below 3050 mV). UP transitions need 1 sample. */
        guard_state_t target;
        if (v < GUARD_V_RADIO_OFF_MV) target = GUARD_RADIO_OFF;
        else if (v < GUARD_V_OK_MV) target = GUARD_LOW;
        else target = GUARD_NORMAL;  /* at/above OK: no down move */
        if (s_state == GUARD_LOW && target == GUARD_LOW)
            target = GUARD_NORMAL;  /* already LOW: no down move */
        if (target == GUARD_NORMAL) {
            /* At/above the OK threshold: UP (1 sample) + reset. */
            if (s_state == GUARD_LOW) s_state = GUARD_NORMAL;
            s_down_streak = 0;
            s_down_target = GUARD_NORMAL;
        } else if (target == s_down_target) {
            if (++s_down_streak >= 2) {
                s_state = target;
                if (target == GUARD_RADIO_OFF)
                    s_last_check_ms = now_ms;
                s_down_streak = 0;
                s_down_target = GUARD_NORMAL;
            }
        } else {
            s_down_target = target;
            s_down_streak = 1;
        }
        break;
    }
    case GUARD_RADIO_OFF:
        /* Resume above 3.10 V (50 mV hysteresis), 1 sample. Back to
         * LOW, not NORMAL: NORMAL needs >= 3.30 V, judged on the
         * next sample. */
        if (v >= GUARD_V_RESUME_MV) {
            s_state = GUARD_LOW;
            s_down_streak = 0;
            s_down_target = GUARD_NORMAL;
        }
        break;
    }
}

uint32_t guard_next_recheck_ms(void)
{
    if (s_state != GUARD_RADIO_OFF) return 0;
    return s_last_check_ms + (uint32_t)GUARD_RECHECK_SEC * 1000u;
}

guard_state_t guard_state(void) { return s_state; }

bool guard_flash_allowed(void) { return s_flash_ok; }

bool guard_radio_allowed(void) { return s_state != GUARD_RADIO_OFF; }

bool guard_low_battery(void) { return s_state != GUARD_NORMAL; }

bool guard_flash_chunk_ok(void)
{
    /* Policy predicate: chunking itself (<=2 ms chunks, >=50 ms sleep)
     * is enforced by the app/flash_store; the guard only gates whether
     * any chunk may run at all. */
    return guard_flash_allowed();
}

bool guard_sup_out_low(bool within_50ms_of_tx, uint32_t now_ms)
{
#if COLLAR_VARIANT_SAFER
    if (within_50ms_of_tx) {
        /* Battery-health flag, not a reset. The cell sagged under TX. */
        s_sup_flag = true;
        return true;
    }
    /* Genuine brown-out outside any TX: VDD < ~2.93 V at rest. */
    s_state = GUARD_RADIO_OFF;
    /* Re-check timing (fix round v4.4-fw-3): the re-check clock
     * starts NOW, and s_have_sample stays true, so the sample at
     * +60 s IS judged — exactly like RADIO_OFF entered via the ADC
     * 2-sample path. The old code set s_last_check_ms = 0 and
     * cleared s_have_sample, which made the first post-RADIO_OFF
     * sample merely ARM the timer (judged only 60 s after that),
     * costing an extra minute of radio silence after every
     * supervisor trip. */
    s_last_check_ms = now_ms;
    s_have_sample = true;
    return true;
#else
    (void)within_50ms_of_tx;
    (void)now_ms;
    return false;  /* no supervisor fitted in Cheapest */
#endif
}

bool guard_sup_flag(void) { return s_sup_flag; }
void guard_sup_flag_clear(void) { s_sup_flag = false; }

int32_t guard_last_sample_mv(void) { return s_last_mv; }
