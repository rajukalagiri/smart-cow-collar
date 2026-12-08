/* collar_features.h — feature pipeline for the v4.4 depth-6 tree.
 *
 * Feature definitions are the v4.4 sim's (v4.4-sim/simulate_v43.py,
 * 12.5 Hz, 10 s windows, 125 samples). The tree uses 11 of the 15 sim
 * features; the other four (mag_mean, sma, rum_z_frac, dom_freq_z) are
 * NOT computed on-collar and are NOT in this struct — the tree never
 * references them (verified by host/gen_tree.py).
 *
 * Units (same as the sim): g for accelerations, degrees for tilt,
 * counts/minute for chew_peaks_min / steps_min, fractions 0..1 for
 * rum_mag_frac / hi3_mag_frac, g for vedba / odba, unitless for gnorm_*.
 *
 * Implementation (features.c): fixed-point DSP (Q14 biquads, Q14 FFT,
 * integer peak detection, integer sums). Float appears only at the final
 * scaling into sim units — a Cortex-M0 without an FPU cannot afford
 * software float in the spectral path (see README §Power).
 *
 * Data flow (the filters are STREAMING — the sim filters whole
 * recordings, so the collar must too):
 *   classifier.c keeps one window of raw samples + the two band-pass
 *   outputs for the same samples, filled by features_stream_push()
 *   as samples arrive from the FIFO; when the window is full it calls
 *   features_compute() once.
 */
#ifndef COLLAR_FEATURES_H
#define COLLAR_FEATURES_H

#include <stdint.h>
#include <stdbool.h>
#include "collar.h"

/* Feature vector in sim units, in the same order as the sim FEATURES list.
 * The tree reads the fields by name (see tree.c) — field order is not
 * load-bearing, but keep it aligned with the sim list for readability. */
typedef struct {
    float mag_std;        /* std of |a| over the window (g) */
    float mag_mean;       /* NOT COMPUTED on-collar (tree never uses it) */
    float sma;            /* NOT COMPUTED on-collar (tree never uses it) */
    float gnorm_x;        /* window-mean g / |g|, X component */
    float gnorm_y;        /* window-mean g / |g|, Y component */
    float gnorm_z;        /* window-mean g / |g|, Z component */
    float rum_z_frac;     /* NOT COMPUTED on-collar (tree never uses it) */
    float rum_mag_frac;   /* Welch 0.8-1.5 Hz fraction of |a| (FFT approx) */
    float hi3_z_frac;     /* NOT COMPUTED on-collar (tree never uses it) */
    float hi3_mag_frac;   /* Welch 3-5 Hz fraction of |a| (FFT approx) */
    float dom_freq_z;     /* NOT COMPUTED on-collar (tree never uses it) */
    float vedba;          /* mean |a - g| (g) */
    float odba;           /* mean sum |a - g| over axes (g) */
    float chew_peaks_min; /* Z 0.8-1.5 Hz band-pass peaks, x6 (per minute) */
    float steps_min;      /* |a| 0.5-3 Hz band-pass peaks, x6 (per minute) */
    float tilt_deg;       /* angle between window-mean g and the standing
                             reference, degrees */
} collar_features_t;

#define FEATURES_WIN_SAMPLES COLLAR_WIN_SAMPLES  /* 125 @ 12.5 Hz */

/* One 10 s window: raw DW12 counts (LSB = 0.977 mg, +/-2 g) plus the
 * streaming band-pass outputs (mg) for the same samples. */
typedef struct {
    int16_t x[FEATURES_WIN_SAMPLES];
    int16_t y[FEATURES_WIN_SAMPLES];
    int16_t z[FEATURES_WIN_SAMPLES];
    int32_t chew_bp[FEATURES_WIN_SAMPLES];  /* Z 0.8-1.5 Hz, mg x 16 */
    int32_t step_bp[FEATURES_WIN_SAMPLES];  /* |a| 0.5-3 Hz, mg x 16 */
} collar_window_t;

/* Gravity state (fix #3, variant S): the 24 h running mean (the
 * de-rotation anchor, persisted in flash) and the stochastic median
 * estimate (the tilt reference, persisted in flash since v3).
 * features_set_reference() seeds the mean (the flash-persisted mean
 * at boot, the sim's stream mean in the host test) and, when the
 * median has no persisted value yet, the median too.
 * features_set_median() overrides the median alone (host test only —
 * measures the converged behaviour; the collar seeds it from flash).
 * features_get_reference() returns the running mean (what flash
 * persists); features_get_median() returns the median estimate. */
void features_set_reference(const int32_t ref_mg[3]);
void features_set_median(const int32_t med_mg[3]);
void features_get_reference(int32_t ref_mg[3]);
void features_get_median(int32_t med_mg[3]);

/* Streaming filter state (DC estimate + band-pass biquads).
 * Reset on power-on / reed reset. The first ~60 s after a reset the
 * filtered features differ from the sim (filter settling) — see README. */
void features_stream_reset(void);
/* Feed one sample (raw DW12 counts) into the streaming filters.
 * Returns the two band-pass outputs for this sample (mg) through the
 * pointers; the caller stores them in the current window. */
void features_stream_push(int16_t x, int16_t y, int16_t z,
                          int32_t *chew_bp_out, int32_t *step_bp_out);

/* Compute all 11 tree features for one complete 10 s window.
 * Returns false if the window is unusable (e.g. |g| ~ 0). */
bool features_compute(const collar_window_t *win, collar_features_t *out);

#endif /* COLLAR_FEATURES_H */
