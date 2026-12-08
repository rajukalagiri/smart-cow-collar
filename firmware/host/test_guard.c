/* test_guard.c — battery guard state machine (pure logic, host).
 *
 * Covers: threshold crossings (3.30 / 3.05 / 3.10 V), hysteresis,
 * the 60 s re-check in RADIO_OFF, the 150 ms post-TX ignore window,
 * the flash-allowed latch, the per-unit calibration offset, and the
 * SUP_OUT flag (Safer build only — compiled twice, see Makefile).
 * Fix #7 (review B8): DOWN transitions need TWO consecutive samples
 * below the threshold for the same target; UP transitions need one;
 * the flash permission is a separate latch (sets >= 3330 mV,
 * clears < 3300 mV).
 * Exit 0 on pass, 1 on any failure.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "guard.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

int main(void)
{
    uint32_t now = 100000;

    /* ---- normal operation ---- */
    guard_init(0);
    guard_sample_mv(3600, now, false);
    CHECK(guard_state() == GUARD_NORMAL, "3600 -> NORMAL");
    CHECK(guard_flash_allowed(), "flash allowed at 3600");
    CHECK(guard_radio_allowed(), "radio allowed at 3600");
    CHECK(!guard_low_battery(), "no low-battery flag at 3600");
    CHECK(guard_flash_chunk_ok(), "chunk ok at 3600");
    CHECK(guard_next_recheck_ms() == 0, "no re-check outside RADIO_OFF");

    /* ---- flash latch starts CLEAR: no flash before a >=3330 sample ---- */
    guard_init(0);
    guard_sample_mv(3310, now += 10000, false);  /* >=3300: NORMAL */
    CHECK(guard_state() == GUARD_NORMAL, "3310 -> NORMAL");
    CHECK(!guard_flash_allowed(),
          "flash latch starts clear: 3310 is NORMAL but flash off");
    guard_sample_mv(3330, now += 10000, false);  /* latch sets */
    CHECK(guard_flash_allowed(), "flash latch sets at 3330");
    guard_sample_mv(3310, now += 10000, false);  /* latch HOLDS 3300-3329 */
    CHECK(guard_flash_allowed() && guard_state() == GUARD_NORMAL,
          "flash latch holds at 3310 (hysteresis)");
    guard_sample_mv(3299, now += 10000, false);  /* latch clears */
    CHECK(!guard_flash_allowed(), "flash latch clears at 3299");
    CHECK(guard_state() == GUARD_NORMAL,
          "one 3299 clears the latch but does NOT move the state");

    /* ---- 3.30 V edge, two-sample rule: 3299 x2 -> LOW ---- */
    guard_init(0);
    guard_sample_mv(3600, now += 10000, false);
    guard_sample_mv(3299, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL,
          "one 3299 does NOT move NORMAL->LOW (needs 2)");
    guard_sample_mv(3299, now += 10000, false);
    CHECK(guard_state() == GUARD_LOW, "two 3299s -> LOW");
    CHECK(!guard_flash_allowed(), "no flash in LOW");
    CHECK(guard_radio_allowed(), "radio still allowed in LOW");
    CHECK(guard_low_battery(), "low-battery flag in LOW");
    CHECK(!guard_flash_chunk_ok(), "no chunk in LOW");
    guard_sample_mv(3300, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL, "one 3300 recovers to NORMAL");
    CHECK(!guard_flash_allowed(),
          "3300 recovers the state but NOT the flash latch (<3330)");

    /* ---- streak target: a more severe sample restarts the count ---- */
    guard_sample_mv(3200, now += 10000, false);  /* toward LOW: streak 1 */
    CHECK(guard_state() == GUARD_NORMAL, "3200 x1: still NORMAL");
    guard_sample_mv(3000, now += 10000, false);  /* toward RADIO_OFF: new */
    CHECK(guard_state() == GUARD_NORMAL,
          "3000 after 3200 does NOT jump (RADIO_OFF streak restarts)");
    guard_sample_mv(3200, now += 10000, false);  /* back toward LOW */
    CHECK(guard_state() == GUARD_NORMAL, "3200 again: still NORMAL");
    guard_sample_mv(3200, now += 10000, false);  /* LOW streak 2 */
    CHECK(guard_state() == GUARD_LOW, "two 3200s in a row -> LOW");

    /* ---- TX-ignore window: a sample within 50 ms after TX is dropped ---- */
    guard_sample_mv(3600, now += 10, true);  /* tx_recent: dropped */
    CHECK(guard_state() == GUARD_LOW, "tx_recent sample dropped (still LOW)");
    guard_sample_mv(3600, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL, "clean 3600 recovers");

    /* ---- calibration offset: +20 mV at the bench point ---- */
    guard_init(20);
    guard_sample_mv(3280, now += 10000, false);  /* 3280 + 20 = 3300 */
    CHECK(guard_state() == GUARD_NORMAL, "3280+20cal -> NORMAL");
    guard_sample_mv(3279, now += 10000, false);  /* 3299 x1: no move */
    CHECK(guard_state() == GUARD_NORMAL, "3279+20cal x1: still NORMAL");
    guard_sample_mv(3279, now += 10000, false);  /* 3299 x2 */
    CHECK(guard_state() == GUARD_LOW, "3279+20cal x2 -> LOW");

    /* ---- RADIO_OFF at 3.05 V, 60 s re-check, 3.10 V resume ---- */
    guard_init(0);
    guard_sample_mv(3600, now += 10000, false);
    guard_sample_mv(3049, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL,
          "one 3049 does NOT jump to RADIO_OFF (needs 2)");
    guard_sample_mv(3049, now += 10000, false);
    CHECK(guard_state() == GUARD_RADIO_OFF, "two 3049s -> RADIO_OFF");
    CHECK(!guard_radio_allowed() && !guard_flash_allowed(),
          "radio+flash off in RADIO_OFF");
    CHECK(guard_next_recheck_ms() == now + 60000,
          "re-check due at now+60s (got %u, want %u)",
          guard_next_recheck_ms(), now + 60000);
    /* Early re-check samples are ignored — even a healthy one. */
    guard_sample_mv(3600, now += 1000, false);
    CHECK(guard_state() == GUARD_RADIO_OFF, "early sample ignored");
    guard_sample_mv(3600, now += 59000, false);  /* now at +60 s */
    CHECK(guard_state() == GUARD_LOW,
          "3600 at re-check -> LOW (resume needs >=3100, NORMAL needs >=3300 on next sample)");
    guard_sample_mv(3600, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL, "next 3600 -> NORMAL");
    CHECK(guard_flash_allowed(), "3600 at re-check sets the flash latch");
    /* Resume hysteresis: 3050..3099 stays off, 3100 resumes. */
    guard_sample_mv(3000, now += 10000, false);
    guard_sample_mv(3000, now += 10000, false);
    CHECK(guard_state() == GUARD_RADIO_OFF, "two 3000s -> RADIO_OFF again");
    guard_sample_mv(3099, now += 60000, false);
    CHECK(guard_state() == GUARD_RADIO_OFF, "3099 stays RADIO_OFF");
    guard_sample_mv(3100, now += 60000, false);
    CHECK(guard_state() == GUARD_LOW, "3100 resumes to LOW");
    /* Direct NORMAL -> RADIO_OFF jump (no LOW stopover) needs 2. */
    guard_init(0);
    guard_sample_mv(3600, now += 10000, false);
    guard_sample_mv(2000, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL, "one 2000: still NORMAL");
    guard_sample_mv(2000, now += 10000, false);
    CHECK(guard_state() == GUARD_RADIO_OFF, "two 2000s jump to RADIO_OFF");
    CHECK(guard_last_sample_mv() == 2000, "last sample recorded");

    /* ---- guard_set_cal_offset (fix #7): offset only, no reset ---- */
    guard_init(0);
    guard_sample_mv(3200, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL, "one 3200: still NORMAL");
    guard_sample_mv(3200, now += 10000, false);
    CHECK(guard_state() == GUARD_LOW, "two 3200s -> LOW");
    guard_set_cal_offset(50);
    CHECK(guard_cal_offset_mv() == 50, "setter stores +50 mV");
    CHECK(guard_state() == GUARD_LOW,
          "setter does NOT reset the state machine");
    CHECK(!guard_flash_allowed(),
          "setter does NOT reset the flash latch");
    /* The offset applies to subsequent samples: 3280 raw + 50 =
     * 3330 calibrated -> NORMAL + flash latch sets. */
    guard_sample_mv(3280, now += 10000, false);
    CHECK(guard_state() == GUARD_NORMAL, "3280+50 -> NORMAL");
    CHECK(guard_flash_allowed(), "3280+50 -> flash latch sets");
    CHECK(guard_last_sample_mv() == 3330, "last sample is calibrated");
    /* And it can go back: -20 mV makes 3310 read 3290 -> LOW again. */
    guard_set_cal_offset(-20);
    CHECK(guard_cal_offset_mv() == -20, "setter stores -20 mV");
    guard_sample_mv(3310, now += 10000, false);
    CHECK(guard_last_sample_mv() == 3290, "3290 calibrated reading");
    guard_sample_mv(3310, now += 10000, false);
    CHECK(guard_state() == GUARD_LOW, "3310-20 x2 -> LOW");

#if COLLAR_VARIANT_SAFER
    /* ---- SUP_OUT (Safer only): near-TX LOW is a flag, else a brown-out ---- */
    guard_init(0);
    guard_sample_mv(3600, now += 10000, false);
    CHECK(guard_sup_out_low(true, now), "SUP_OUT LOW near TX returns true");
    CHECK(guard_sup_flag(), "SUP_OUT flag latched");
    CHECK(guard_state() == GUARD_NORMAL, "near-TX LOW does not change state");
    guard_sup_flag_clear();
    CHECK(!guard_sup_flag(), "flag clears");
    CHECK(guard_sup_out_low(false, now), "SUP_OUT LOW away from TX returns true");
    CHECK(guard_state() == GUARD_RADIO_OFF, "away-from-TX LOW forces RADIO_OFF");
#else
    /* Cheapest: no supervisor fitted — the call is a no-op. */
    guard_init(0);
    guard_sample_mv(3600, now += 10000, false);
    CHECK(!guard_sup_out_low(true, now), "Cheapest SUP_OUT is a no-op");
    CHECK(guard_state() == GUARD_NORMAL, "Cheapest SUP_OUT changes nothing");
#endif

    /* ---- guard window: median-of-3 (fix round v4.4-fw-3, audit #3) ---- */
    guard_init(0);
    guard_sample_mv(3600, now += 10000, false);  /* latch sets */
    CHECK(guard_flash_allowed(), "window test setup: latch set");
    /* One post-TX dip cannot move the median: 3600, 2900 (dip),
     * 3600 -> median 3600 -> stays NORMAL. The OLD single-sample
     * design would have judged the 2900 alone. */
    guard_window_reset();
    CHECK(!guard_window_add(3600, now, false), "window: 1st add not full");
    CHECK(guard_window_count() == 1, "window count 1");
    CHECK(!guard_window_add(2900, now, false), "window: 2nd add not full");
    CHECK(guard_window_add(3600, now, false), "window: 3rd add full");
    guard_window_judge(now += 10000);
    CHECK(guard_state() == GUARD_NORMAL,
          "median(3600,2900,3600)=3600: stays NORMAL (dip rejected)");
    CHECK(guard_last_sample_mv() == 3600, "judged sample is the median");
    /* Two genuine lows DO move it: 3200, 3200, 3600 -> median 3200
     * (one window below threshold: streak 1, still NORMAL); a
     * second such window -> LOW (2-consecutive-window rule). */
    guard_window_reset();
    guard_window_add(3200, now, false);
    guard_window_add(3200, now, false);
    guard_window_add(3600, now, false);
    guard_window_judge(now += 10000);
    CHECK(guard_state() == GUARD_NORMAL,
          "first low-median window: still NORMAL (needs 2)");
    guard_window_reset();
    guard_window_add(3200, now, false);
    guard_window_add(3200, now, false);
    guard_window_add(3200, now, false);
    guard_window_judge(now += 10000);
    CHECK(guard_state() == GUARD_LOW,
          "second low-median window -> LOW");
    /* tx_recent sub-samples are dropped and do not count. */
    guard_window_reset();
    CHECK(!guard_window_add(2900, now, true),
          "tx_recent sub-sample dropped (not counted)");
    CHECK(guard_window_count() == 0, "window count still 0 after drop");
    guard_window_add(3600, now, false);
    guard_window_add(3600, now, false);
    CHECK(!guard_window_add(2900, now, true),
          "second tx_recent drop does not complete the window");
    CHECK(guard_window_count() == 2, "window count 2 after drops");
    CHECK(guard_window_add(3600, now, false), "3rd clean add completes");
    guard_window_judge(now += 10000);
    CHECK(guard_state() == GUARD_NORMAL,
          "window with dropped dips judges 3600 -> NORMAL");
    /* Two-sample window judges the LOWER (conservative). */
    guard_window_reset();
    guard_window_add(3600, now, false);
    guard_window_add(3200, now, false);
    guard_window_judge(now += 10000);
    CHECK(guard_last_sample_mv() == 3200,
          "2-sample window judges the lower (3200, got %d)",
          (int)guard_last_sample_mv());
    /* Empty window judges nothing. */
    guard_window_reset();
    {
        int32_t before = guard_last_sample_mv();
        guard_window_judge(now += 10000);
        CHECK(guard_last_sample_mv() == before,
              "empty window judges nothing");
    }

    if (failures == 0) printf("RESULT: PASS — guard\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
