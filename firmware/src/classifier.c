/* classifier.c — window accumulation + per-minute aggregation.
 * See classifier.h for the design notes (never-gate rule,
 * unusable-window policy).
 *
 * The gravity reference lives in features.c (fix #3): the 24 h
 * running mean (de-rotation anchor, persisted in flash) and the
 * stochastic median estimate (tilt reference), updated once per
 * completed window inside features_compute(). The old quiet-minute
 * reference EMA that lived here (classifier.c:153-162) is DELETED —
 * it chased the resting posture and fought the de-rotation anchor.
 * classifier_set/get_reference() now delegate to features.c.
 *
 * Posture means: features_compute() does not return the window-mean
 * gravity, so the classifier recomputes it from the raw window
 * (integer mg sums — the same counts_to_mg conversion, 0.977 mg/LSB,
 * kept local so this file never depends on features.c internals).
 *
 * Activity: the payload's activity byte is the mean VeDBA (features
 * vedba, in g) over the minute's windows, converted to mg here.
 */
#include "classifier.h"
#include <string.h>

static collar_window_t s_win;
static uint8_t s_win_pos = 0;          /* samples in current window */
static uint8_t s_win_count = 0;        /* windows in current minute */
static uint16_t s_class_sec[CLS_COUNT];
static int64_t s_posture_sum_mg[3];    /* sum of window-mean g, mg */
static int64_t s_vedba_sum_mg = 0;     /* sum of window vedba, mg */
static collar_class_t s_last_class = CLS_RESTING;
static int8_t s_temp_c = 25;
static int32_t s_vbat_mv = 3600;

void classifier_init(void)
{
    memset(&s_win, 0, sizeof(s_win));
    s_win_pos = 0;
    s_win_count = 0;
    memset(s_class_sec, 0, sizeof(s_class_sec));
    s_posture_sum_mg[0] = s_posture_sum_mg[1] = s_posture_sum_mg[2] = 0;
    s_vedba_sum_mg = 0;
    s_last_class = CLS_RESTING;
    features_stream_reset();
}

/* The gravity reference is owned by features.c (fix #3) — these
 * delegate. set seeds both the running mean and the median estimate
 * from one vector (the flash-persisted mean at boot); get returns
 * the running mean (what flash persists). Call
 * classifier_set_median() after set to restore the persisted median
 * (flash_store v3) instead of the mean seed. */
void classifier_set_reference(const int32_t ref_mg[3])
{
    features_set_reference(ref_mg);
}

void classifier_get_reference(int32_t ref_mg[3])
{
    features_get_reference(ref_mg);
}

void classifier_set_median(const int32_t med_mg[3])
{
    features_set_median(med_mg);
}

void classifier_get_median(int32_t med_mg[3])
{
    features_get_median(med_mg);
}

void classifier_set_temp_c(int8_t temp_c) { s_temp_c = temp_c; }
void classifier_set_battery_mv(int32_t vbat_mv) { s_vbat_mv = vbat_mv; }

/* DW12 counts -> mg, rounded (same conversion as features.c). */
static int32_t counts_to_mg_local(int16_t c)
{
    int32_t v = (int32_t)c * DW12_LSB_MG_X1000;
    return (v >= 0) ? (v + 500) / 1000 : (v - 500) / 1000;
}

static void classify_current_window(void)
{
    collar_features_t f;
    collar_class_t cls = CLS_RESTING;  /* unusable window -> resting */
    int64_t sx = 0, sy = 0, sz = 0;

    for (int i = 0; i < FEATURES_WIN_SAMPLES; i++) {
        sx += counts_to_mg_local(s_win.x[i]);
        sy += counts_to_mg_local(s_win.y[i]);
        sz += counts_to_mg_local(s_win.z[i]);
    }
    /* Window-mean gravity, mg (accumulated for the minute posture). */
    s_posture_sum_mg[0] += sx / FEATURES_WIN_SAMPLES;
    s_posture_sum_mg[1] += sy / FEATURES_WIN_SAMPLES;
    s_posture_sum_mg[2] += sz / FEATURES_WIN_SAMPLES;

    if (features_compute(&s_win, &f)) {
        cls = tree_classify(&f);
        /* vedba is in g; keep the minute sum in mg (rounded). */
        s_vedba_sum_mg += (int64_t)(f.vedba * 1000.0f + 0.5f);
    }
    /* else: features_compute failed (no usable gravity) — the window
     * still counts as 10 s of resting and its posture mean above is
     * still accumulated, so no time goes missing from the minute. */
    s_last_class = cls;
    s_class_sec[cls] += COLLAR_WIN_SEC;
    s_win_count++;
}

bool classifier_feed_sample(int16_t x, int16_t y, int16_t z,
                            collar_class_t *completed)
{
    int32_t chew, step;
    features_stream_push(x, y, z, &chew, &step);
    s_win.x[s_win_pos] = x;
    s_win.y[s_win_pos] = y;
    s_win.z[s_win_pos] = z;
    s_win.chew_bp[s_win_pos] = chew;
    s_win.step_bp[s_win_pos] = step;
    s_win_pos++;
    if (s_win_pos >= FEATURES_WIN_SAMPLES) {
        s_win_pos = 0;
        classify_current_window();
        if (completed != NULL) *completed = s_last_class;
        return true;
    }
    return false;
}

int classifier_feed_fifo(const int16_t *x, const int16_t *y,
                         const int16_t *z, uint8_t n)
{
    int done = 0;
    if (x == NULL || y == NULL || z == NULL) return 0;
    for (uint8_t i = 0; i < n; i++)
        if (classifier_feed_sample(x[i], y[i], z[i], NULL)) done++;
    return done;
}

uint8_t classifier_windows_in_minute(void) { return s_win_count; }
collar_class_t classifier_last_class(void) { return s_last_class; }

bool classifier_minute_summary(minute_summary_t *out)
{
    if (out == NULL || s_win_count < CLASSIFIER_WINDOWS_PER_MINUTE)
        return false;

    out->eat_s = (uint8_t)s_class_sec[CLS_EATING];
    out->rum_s = (uint8_t)s_class_sec[CLS_RUMINATION];
    out->rest_s = (uint8_t)s_class_sec[CLS_RESTING];
    out->walk_s = (uint8_t)s_class_sec[CLS_WALKING];
    out->posture_mg[0] = (int16_t)(s_posture_sum_mg[0] / s_win_count);
    out->posture_mg[1] = (int16_t)(s_posture_sum_mg[1] / s_win_count);
    out->posture_mg[2] = (int16_t)(s_posture_sum_mg[2] / s_win_count);
    out->activity_mg = (int32_t)(s_vedba_sum_mg / s_win_count);
    out->temp_c = s_temp_c;
    out->vbat_mv = s_vbat_mv;
    out->sequence = 0;  /* app-filled, see classifier.h */

    /* No reference update here (fix #3): the gravity reference lives
     * in features.c and is updated once per completed window inside
     * features_compute(). The old quiet-minute EMA is deleted. */

    /* Reset the minute accumulators (the window position is untouched:
     * windows never straddle a minute boundary because 6 x 10 s = 60 s
     * exactly, and classify_current_window() runs on window completion). */
    memset(s_class_sec, 0, sizeof(s_class_sec));
    s_posture_sum_mg[0] = s_posture_sum_mg[1] = s_posture_sum_mg[2] = 0;
    s_vedba_sum_mg = 0;
    s_win_count = 0;
    return true;
}
