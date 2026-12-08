/* classifier.h — window accumulation + per-minute aggregation.
 *
 * Owns the 125-sample window buffers (raw + chew_bp/step_bp), feeds
 * samples through features_stream_push() as they arrive from the FIFO,
 * and on every completed 10 s window calls features_compute() +
 * tree_classify(). Six windows make one minute; the minute summary is
 * what payload.c consumes.
 *
 * THE MINUTE SUMMARY STRUCT is defined HERE (the producer). payload.h
 * includes this header; the struct carries exactly the fields the
 * payload needs, nothing else.
 *
 * Gravity reference (fix #3, variant S): the 24 h running gravity
 * MEAN (the de-rotation anchor) and the stochastic MEDIAN estimate
 * (the tilt reference) live in features.c, updated once per
 * completed window (mean) and once per sample (median, deliberately
 * slow so it does not chase posture bouts). The old quiet-minute
 * reference EMA that lived here is DELETED. Both are persisted in
 * flash (flash_store v3); classifier_set_reference() seeds the mean
 * and classifier_set_median() seeds the median (host test: the sim's
 * stream mean/median; field: the flash-stored values, or G24_C
 * (-68, 709, 449) mg on a brand-new collar — fix round v4.4-fw-3,
 * N3 — until the first windows arrive).
 *
 * Classification is NEVER gated on INT1 or the sleep state (README
 * §3.2, sim §2.4): every completed window is classified, whatever
 * the accelerometer's wake state is.
 *
 * No dynamic allocation. All state is static; classifier_init()
 * resets it (power-on / reed reset).
 */
#ifndef CLASSIFIER_H
#define CLASSIFIER_H

#include <stdint.h>
#include <stdbool.h>
#include "collar.h"
#include "collar_features.h"
#include "tree.h"

#define CLASSIFIER_WINDOWS_PER_MINUTE 6  /* 6 x 10 s = 60 s */

/* One minute of behaviour, in payload units. The sequence is filled
 * by the APP (from flash_store's counter), not by the classifier —
 * the classifier leaves it 0. temp_c / vbat_mv are the latest values
 * the app pushed in (classifier_set_temp_c / classifier_set_battery_mv);
 * if the app never pushes them they stay at the init defaults
 * (temp 25 C, vbat 3600 mV — clearly labelled defaults, not readings). */
typedef struct {
    uint8_t  eat_s;        /* seconds classified eating */
    uint8_t  rum_s;        /* seconds classified ruminating */
    uint8_t  rest_s;       /* seconds classified resting */
    uint8_t  walk_s;       /* seconds classified walking */
    int16_t  posture_mg[3]; /* minute-mean gravity vector, mg */
    int32_t  activity_mg;  /* mean VeDBA over the minute's windows, mg */
    int8_t   temp_c;       /* latest DW12 OUT_T reading, deg C */
    int32_t  vbat_mv;      /* latest calibrated VBAT reading, mV */
    uint16_t sequence;     /* app-filled (flash_store counter) */
} minute_summary_t;

/* Reset all state (power-on / reed reset). Also resets the streaming
 * filters (features_stream_reset). The standing reference is NOT reset
 * here — it survives in flash_store; call classifier_set_reference()
 * after init to restore it. */
void classifier_init(void);

/* Seed/replace the running gravity mean (mg, the de-rotation anchor).
 * Also calls features_set_reference(), which seeds the median estimate
 * from the same vector — call classifier_set_median() after it to
 * restore the persisted median (flash_store v3). The host test passes
 * the sim's stream mean verbatim. */
void classifier_set_reference(const int32_t ref_mg[3]);
/* Current running gravity mean (mg) — for flash_store to persist. */
void classifier_get_reference(int32_t ref_mg[3]);
/* Seed/replace the median estimate (mg, the tilt reference) — calls
 * features_set_median(). The host test passes the sim's stream median
 * verbatim; the collar passes the flash-persisted median. */
void classifier_set_median(const int32_t med_mg[3]);
/* Current median estimate (mg) — for flash_store to persist (v3). */
void classifier_get_median(int32_t med_mg[3]);

/* Latest temperature / battery, pushed by the app (once a minute). */
void classifier_set_temp_c(int8_t temp_c);
void classifier_set_battery_mv(int32_t vbat_mv);

/* Feed one FIFO sample (raw DW12 counts). Returns the class of a
 * window that JUST completed (via *completed, true only on the 125th
 * sample of a window), or false with *completed untouched. The window
 * buffers live here, not in the caller. */
bool classifier_feed_sample(int16_t x, int16_t y, int16_t z,
                            collar_class_t *completed);
/* Convenience: feed n samples from parallel arrays. Returns the
 * number of windows completed during the call. */
int classifier_feed_fifo(const int16_t *x, const int16_t *y,
                         const int16_t *z, uint8_t n);

/* Windows completed in the current (incomplete) minute, 0..5. */
uint8_t classifier_windows_in_minute(void);
/* Class of the most recently completed window (CLS_RESTING before any
 * window completes). */
collar_class_t classifier_last_class(void);

/* Take the minute summary. Returns true and fills *out when 6 windows
 * have accumulated (a full minute); returns false otherwise and leaves
 * *out untouched. On success the accumulators reset for the next
 * minute and the standing-reference EMA is updated if the minute was
 * quiet (see the header note). A window that features_compute()
 * rejects (no usable gravity) counts as 10 s of RESTING — the collar
 * must not silently drop time from the minute. */
bool classifier_minute_summary(minute_summary_t *out);

#endif /* CLASSIFIER_H */
