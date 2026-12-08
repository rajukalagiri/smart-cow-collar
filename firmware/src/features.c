/* features.c — fixed-point feature pipeline for the v4.4 depth-6 tree.
 *
 * Feature definitions: v4.4-sim/simulate_v43.py (12.5 Hz, 10 s windows),
 * as retrained for fix #3 (variant S — see host/gen_tree_s.py):
 *   - Butterworth band-pass filters: Q14 Direct-Form-II transposed
 *     biquads, coefficients from dsp_coeffs.h (scipy butter(2, ...)).
 *     Chew/step filters run on the COLLAR-frame stream (unchanged).
 *   - Band fractions: Goertzel periodogram at the sim's exact Welch bins
 *     (df = 0.1 Hz, k = 5..50), Hann window, mean removed.
 *   - Peak counts: scipy find_peaks semantics (distance + prominence).
 *   - Means / std / vedba / odba: integer sums, float only at the
 *     final scaling into sim units.
 *   - Posture (fix #3): the 24 h running gravity MEAN is de-rotated
 *     onto G24_C (collar_cal.h) by a minimal rotation (Rodrigues,
 *     Q14) before gnorm_* are computed; tilt is the angle between
 *     the raw window gravity and the stochastic MEDIAN estimate
 *     (both collar-frame — a rotation preserves angles, so tilt is
 *     mount-invariant). The mean/median state is updated once per
 *     completed window, AFTER that window's features are computed.
 *
 * Differences from the sim (measured by host/test_features.c):
 *   1. The sim filters whole recordings after removing the WHOLE-
 *      RECORDING mean; the collar streams, so the DC estimate is a slow
 *      EMA (tau ~ 41 s). The first ~60 s after a reset differs.
 *   2. The sim runs find_peaks on the whole recording; the collar runs
 *      it per 10 s window, so peaks at a window edge can be missed.
 *   3. Fixed-point rounding (Q14) — measured, small.
 *   4. The sim's variant-S features use the WHOLE-STREAM mean/median
 *      (offline); the collar uses the running estimates, which
 *      converge over ~1 day (mean) and ~10 min (median) from the
 *      flash-persisted seed. test_features seeds both from the sim's
 *      values to measure the converged behaviour; the warm-up
 *      transient is documented in the README.
 */
#include "collar_features.h"
#include "collar_cal.h"
#include "dsp_coeffs.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DSP_Q        14
#define DSP_Q_ONE    (1 << DSP_Q)
#define MG_PER_G     1000

/* ------------------------------------------------------------------ utils */

/* Convert DW12 raw counts (LSB = 0.977 mg) to mg, rounded to nearest. */
static int32_t counts_to_mg(int16_t c)
{
    int32_t v = (int32_t)c * DW12_LSB_MG_X1000;
    return (v >= 0) ? (v + 500) / 1000 : (v - 500) / 1000;
}

/* Integer sqrt (Newton, int64) — |a| per sample and |g|. */
static int32_t isqrt64(int64_t x)
{
    if (x <= 0) return 0;
    int64_t r = x;
    int64_t y = (r + 1) >> 1;
    while (y < r) { r = y; y = (r + x / r) >> 1; }
    return (int32_t)r;
}

/* ------------------------------------------------------------------ biquad
 * Direct-Form-II transposed, Q14 coefficients.
 *
 * SCALING (this matters — a naive integer-mg biquad loses ~3 mg RMS):
 * the samples are carried in Q14 (mg * 2^14) THROUGH the cascade and the
 * states are int64 in Q28 (mg * 2^28). Truncating the output to integer
 * mg after every biquad step throws away up to 1 mg per step, and the
 * resonator feedback (poles at r = 0.906) amplifies that into ~3.4 mg
 * RMS of error in the filtered signal — enough to move chew-peak counts
 * by ~3/min and drop rumination recall from 0.810 to 0.733 (measured
 * 2026-12-01, host/test_features.c). Keeping Q14 through the cascade
 * removes the error; only the final output is truncated (to mg x 16).
 * States are int64 so a large DC-offset transient cannot overflow. */
typedef struct {
    int64_t s1, s2;   /* Q28 */
} biquad_state_t;

/* Input and output in Q14 (mg * 2^14). c = [b0, b1, b2, a1, a2], Q14. */
static int32_t biquad_step(const int16_t c[5], biquad_state_t *st, int32_t x)
{
    /* y   = b0*x + s1            (Q28 -> Q14)
     * s1' = b1*x - a1*y + s2    (Q28)
     * s2' = b2*x - a2*y         (Q28) */
    int64_t y = ((int64_t)c[0] * x + st->s1) >> DSP_Q;
    int32_t y_q14 = (int32_t)y;
    st->s1 = (int64_t)c[1] * x - (int64_t)c[3] * y_q14 + st->s2;
    st->s2 = (int64_t)c[2] * x - (int64_t)c[4] * y_q14;
    return y_q14;
}

/* Two-section cascade (the sim's butter(2, bandpass) = 2 SOS sections).
 * Input/output in Q14. */
typedef struct {
    biquad_state_t sec[2];
} sos_state_t;

static int32_t sos_step(const int16_t sos[2][5], sos_state_t *st, int32_t x)
{
    int32_t y = biquad_step(sos[0], &st->sec[0], x);
    return biquad_step(sos[1], &st->sec[1], y);
}

static void sos_reset(sos_state_t *st)
{
    memset(st, 0, sizeof(*st));
}

/* ------------------------------------------------------- streaming state
 * Gravity state (fix #3, variant S): the collar is mount-robust
 * because every window's gravity is de-rotated into the canonical
 * frame before gnorm and tilt are computed.
 *   g_mean_q8[3]   — 24 h running gravity MEAN, the de-rotation
 *                     anchor. EMA per completed window, alpha =
 *                     1/8192 (shift 13, tau ~ 22.7 h at 10 s/window).
 *                     Stored Q8 (mg x 256): a plain-int32-mg EMA
 *                     with shift 13 would STALL — (w-mean)>>13 is 0
 *                     for any realistic difference (< 8192 mg) — so
 *                     the mean is kept at sub-mg resolution and
 *                     converted to mg (>>8) where it is used.
 *                     Persisted in flash (flash_store, in mg) so a
 *                     reboot resumes from the converged mean. On a
 *                     brand-new collar (no flash record) it starts
 *                     at G24_C (-68, 709, 449) mg (fix round
 *                     v4.4-fw-3, N3) — the pooled neck-mount mean —
 *                     NOT (0,0,1000): the old default cost most of
 *                     the first day's rumination recall (Grok
 *                     re-review: 46% rumination, 0% worst 5%
 *                     cold-started on 300 virtual cows). The
 *                     de-rotation is still approximate on day 1
 *                     (the mean converges with tau ~22.7 h), but
 *                     it starts ~40x closer to a real neck mount.
 *   g_median_q8[3] — stochastic MEDIAN estimate (Q8, mg x 256), the
 *                     tilt reference. Updated on every 10th sample
 *                     in features_stream_push (step 1 Q8 unit per
 *                     update, max slew ~0.05 mg/window): the
 *                     sign-based stochastic-median update converges
 *                     on the median of the RAW-sample distribution
 *                     — which is what the sim's tilt reference is.
 *                     The rate was SWEPT (exact Python replication
 *                     of this update, 2026-12-01): every-sample
 *                     updates chase posture bouts (145 mg drift in
 *                     75 windows, tilt error 2.78 deg mean,
 *                     rumination recall 0.588 vs 0.937); every-10th
 *                     gives 0.37 deg mean / 1.04 deg p95; every-25th
 *                     gives 0.20 deg but the first-boot warm-up
 *                     stretches past a day for a large mean-median
 *                     gap. A per-window update would converge on
 *                     the median of WINDOW MEANS instead, which
 *                     differs by 50-100 mg from the raw-sample
 *                     median.
 *                     Persisted in flash (flash_store v3, in mg)
 *                     so every boot resumes the converged value.
 *                     FIRST-BOOT WARM-UP (no persisted median yet):
 *                     seeded from the flash mean and converging at
 *                     ~0.05 mg/window — measured tilt error 1.38
 *                     deg mean in hour 0, ~1-1.5 deg in hours 1-2,
 *                     ~0.4 deg once converged; a cow whose
 *                     mean-median gap is ~100 mg (cow1) takes over
 *                     a day. Only the first day is affected, and
 *                     the median is saved to flash as it converges,
 *                     so reboots resume the progress. During
 *                     warm-up the tilt is the mean-based (variant
 *                     AB) tilt instead.
 * The median is used for tilt because it is the better standing
 * estimate (cow4 rumination tilt 2.5 deg vs the median, 9.2 deg vs
 * the mean); the mean is used for the de-rotation anchor because
 * the mean IS rotation-equivariant and the median is not. Tilt is
 * computed in the collar frame (angle between two collar-frame
 * vectors), so it is mount-invariant by construction. */
static int32_t g_mean_q8[3] = { G24_C_MG_X * 256, G24_C_MG_Y * 256,
                                G24_C_MG_Z * 256 };  /* mg x 256, N3 seed */
static int32_t g_median_q8[3] = { G24_C_MG_X * 256, G24_C_MG_Y * 256,
                                  G24_C_MG_Z * 256 }; /* mg x 256, N3 seed */
static uint32_t g_median_sub = 0;  /* subsample phase counter */
static int32_t g_dc_mg[3];                    /* slow DC estimate, mg */
static bool    g_dc_init = false;
static sos_state_t g_chew;                     /* Z 0.8-1.5 Hz */
static sos_state_t g_step;                     /* |a| 0.5-3 Hz */

/* EMA shift for the 24 h running mean (alpha 1/8192 per window). */
#define GRAV_MEAN_SHIFT 13
/* Sub-mg resolution of the running mean/median (Q8: 1 mg = 256 units). */
#define GRAV_MEAN_Q 8
/* Stochastic-median step (Q8 units per update; 1 unit = 0.0039 mg)
 * and update cadence (one update per GRAV_MEDIAN_SUBSAMPLE samples).
 * Effective max slew is 1 Q8 unit per 10 samples = ~0.05 mg/window.
 * The rate was SWEPT in Python (exact replication of this update,
 * 2026-12-01): every-sample updates (K=1) chase posture bouts and
 * give 2.78 deg mean tilt error; K=10 gives 0.37 deg mean / 1.04 deg
 * p95; K=25 gives 0.20 deg but the first-boot warm-up from the mean
 * seed stretches past a day for a large mean-median gap. K=10 is
 * the chosen balance. See the state note above for the warm-up. */
#define GRAV_MEDIAN_STEP_Q8 1
#define GRAV_MEDIAN_SUBSAMPLE 10

void features_set_reference(const int32_t ref_mg[3])
{
    /* Seeds BOTH the running mean (de-rotation anchor, persisted)
     * and the median estimate (tilt reference) — at boot both start
     * from the flash-persisted mean; the median then converges on
     * its own. */
    g_mean_q8[0] = ref_mg[0] << GRAV_MEAN_Q;
    g_mean_q8[1] = ref_mg[1] << GRAV_MEAN_Q;
    g_mean_q8[2] = ref_mg[2] << GRAV_MEAN_Q;
    g_median_q8[0] = ref_mg[0] << GRAV_MEAN_Q;
    g_median_q8[1] = ref_mg[1] << GRAV_MEAN_Q;
    g_median_q8[2] = ref_mg[2] << GRAV_MEAN_Q;
}

/* Override the median estimate alone (host test only): seeds the
 * steady-state median so test_features measures the converged
 * behaviour, not the first-boot warm-up transient (hours). The
 * collar never calls this — its median converges from the mean
 * seed on first boot and is then persisted in flash. */
void features_set_median(const int32_t med_mg[3])
{
    g_median_q8[0] = med_mg[0] << GRAV_MEAN_Q;
    g_median_q8[1] = med_mg[1] << GRAV_MEAN_Q;
    g_median_q8[2] = med_mg[2] << GRAV_MEAN_Q;
}

/* The running mean (what flash persists), in mg. */
void features_get_reference(int32_t ref_mg[3])
{
    ref_mg[0] = g_mean_q8[0] >> GRAV_MEAN_Q;
    ref_mg[1] = g_mean_q8[1] >> GRAV_MEAN_Q;
    ref_mg[2] = g_mean_q8[2] >> GRAV_MEAN_Q;
}

/* The median estimate (what flash persists, v3), in mg. */
void features_get_median(int32_t med_mg[3])
{
    med_mg[0] = g_median_q8[0] >> GRAV_MEAN_Q;
    med_mg[1] = g_median_q8[1] >> GRAV_MEAN_Q;
    med_mg[2] = g_median_q8[2] >> GRAV_MEAN_Q;
}

void features_stream_reset(void)
{
    g_dc_init = false;
    sos_reset(&g_chew);
    sos_reset(&g_step);
}

void features_stream_push(int16_t x, int16_t y, int16_t z,
                          int32_t *chew_bp_out, int32_t *step_bp_out)
{
    int32_t xm = counts_to_mg(x);
    int32_t ym = counts_to_mg(y);
    int32_t zm = counts_to_mg(z);

    /* Stochastic median estimate (fix #3): sign-based update toward
     * the raw sample, so it converges on the median of the
     * raw-sample distribution (the sim's tilt reference). A
     * per-window update would converge on the median of window
     * means instead (tilt error ~3-6 deg — measured 2026-12-01).
     * The update runs on every 10th sample only
     * (GRAV_MEDIAN_SUBSAMPLE): at the full per-sample rate the
     * estimator chases posture bouts (2.78 deg mean tilt error);
     * subsampled it holds 0.37 deg mean / 1.04 deg p95. The
     * subsample is a systematic 1-in-10 of the same stream, so the
     * target median is unchanged — only the slew rate drops. */
    if ((++g_median_sub % GRAV_MEDIAN_SUBSAMPLE) == 0) {
        int32_t sv[3] = { xm, ym, zm };
        for (int a = 0; a < 3; a++) {
            int32_t m = g_median_q8[a] >> GRAV_MEAN_Q;
            if (sv[a] > m) g_median_q8[a] += GRAV_MEDIAN_STEP_Q8;
            else if (sv[a] < m) g_median_q8[a] -= GRAV_MEDIAN_STEP_Q8;
        }
    }

    if (!g_dc_init) {
        g_dc_mg[0] = xm; g_dc_mg[1] = ym; g_dc_mg[2] = zm;
        g_dc_init = true;
    } else {
        /* Slow EMA, alpha = 1/512 (tau ~ 41 s at 12.5 Hz). Tracks posture
         * drift; the 0.8-1.5 Hz chew band is far above the EMA corner. */
        g_dc_mg[0] += (xm - g_dc_mg[0]) >> 9;
        g_dc_mg[1] += (ym - g_dc_mg[1]) >> 9;
        g_dc_mg[2] += (zm - g_dc_mg[2]) >> 9;
    }

    /* Chew filter on Z with the DC estimate removed (the sim removes the
     * whole-recording mean; the EMA is the streaming equivalent).
     * Input is converted to Q14; the output is returned in mg x 16
     * (see the biquad scaling note above). */
    int32_t chew_q14 = sos_step(DSP_CHEW_SOS, &g_chew,
                                (zm - g_dc_mg[2]) << DSP_Q);
    *chew_bp_out = chew_q14 >> (DSP_Q - 4);

    /* Steps filter on |a| - 1 g (the sim subtracts exactly 1.0 g). */
    int32_t mag = isqrt64((int64_t)xm * xm + (int64_t)ym * ym + (int64_t)zm * zm);
    int32_t step_q14 = sos_step(DSP_STEP_SOS, &g_step,
                                (mag - MG_PER_G) << DSP_Q);
    *step_bp_out = step_q14 >> (DSP_Q - 4);
}

/* ------------------------------------------------------------- peak count
 * scipy find_peaks(x, distance=D, prominence=P) semantics:
 * local maxima (plateau-aware, middle of a plateau), prominence = peak
 * height minus the higher of the two bases (lowest contour before a
 * higher sample or the edge), then a greedy distance filter by height.
 * Returns the number of peaks found (<= max_peaks stored in out_idx). */
static int find_peaks(const int32_t *x, int n, int distance,
                      int32_t prominence_min, int *out_idx, int max_peaks)
{
    int cand[FEATURES_WIN_SAMPLES];
    int ncand = 0;
    int i = 0;
    while (i < n) {
        if (i == 0 || i == n - 1) { i++; continue; }
        if (x[i] > x[i - 1] && x[i] >= x[i + 1]) {
            /* Plateau: extend right while equal, take the middle. */
            int j = i;
            while (j + 1 < n && x[j + 1] == x[i]) j++;
            if (j + 1 >= n || x[j + 1] < x[i]) {
                cand[ncand++] = (i + j) / 2;
                i = j + 1;
                continue;
            }
        }
        i++;
    }
    if (ncand == 0) return 0;

    /* Prominence filter. */
    int kept[FEATURES_WIN_SAMPLES];
    int nkeep = 0;
    for (int c = 0; c < ncand; c++) {
        int p = cand[c];
        int32_t h = x[p];
        int32_t left_min = h, right_min = h;
        int32_t m = h;
        for (int j = p - 1; j >= 0; j--) {
            if (x[j] > h) break;
            if (x[j] < m) m = x[j];
        }
        left_min = m;
        m = h;
        for (int j = p + 1; j < n; j++) {
            if (x[j] > h) break;
            if (x[j] < m) m = x[j];
        }
        right_min = m;
        int32_t base = left_min > right_min ? left_min : right_min;
        if (h - base >= prominence_min) kept[nkeep++] = p;
    }
    if (nkeep == 0) return 0;

    /* Distance filter: tallest first, drop peaks within `distance`. */
    for (int a = 0; a < nkeep; a++)
        for (int b = a + 1; b < nkeep; b++)
            if (x[kept[b]] > x[kept[a]]) {
                int t = kept[a]; kept[a] = kept[b]; kept[b] = t;
            }
    int nout = 0;
    for (int a = 0; a < nkeep && nout < max_peaks; a++) {
        bool ok = true;
        for (int b = 0; b < nout; b++)
            if (abs(kept[a] - out_idx[b]) < distance) { ok = false; break; }
        if (ok) out_idx[nout++] = kept[a];
    }
    return nout;
}

/* --------------------------------------------------- Goertzel band power
 * One bin of the Hann-windowed, mean-removed magnitude periodogram.
 * coeff = 2*cos(2*pi*k/125) in Q14 (dsp_coeffs.h). Returns power in
 * (mg^2) units, scaled by the window — the scale cancels in the band
 * fractions, which is all the tree uses. */
static int64_t goertzel_power(const int32_t *xw, int n, int16_t coeff_q14)
{
    int32_t s1 = 0, s2 = 0;
    for (int i = 0; i < n; i++) {
        int64_t s = (int64_t)xw[i]
                  + (((int64_t)coeff_q14 * s1) >> DSP_Q) - s2;
        s2 = s1;
        s1 = (int32_t)s;
    }
    /* P = s1^2 + s2^2 - coeff*s1*s2 (coeff in Q14). */
    int64_t p = (int64_t)s1 * s1 + (int64_t)s2 * s2
              - (((int64_t)coeff_q14 * s1 * s2) >> DSP_Q);
    return p < 0 ? 0 : p;
}

/* -------------------------------------------------- minimal rotation
 * derotate_gravity(): minimal rotation (Rodrigues, Q14 fixed point)
 * taking the running gravity mean onto G24_C (collar_cal.h),
 * applied to one vector (mg in, mg out). All intermediates int64.
 *   f = mean/|mean|, t = G24_C/|G24_C| (Q14 unit vectors)
 *   axis = f x t, s = |axis| = sin(theta), c = f.t = cos(theta)
 *   R = I + s*K + (1-c)*K^2, K = skew(axis/|axis|)
 * If mean and G24_C are (near-)parallel, R = I; if antiparallel,
 * a 180-degree rotation about a perpendicular axis (X unless the
 * mean is along X). The antiparallel case cannot occur in practice
 * (mean and G24_C are < 50 deg apart) but the function is total.
 * If the mean is unusable (|mean| < 100 mg) the vector passes
 * through unchanged — a wrong de-rotation is worse than none. */
static void derotate_gravity(int32_t gx, int32_t gy, int32_t gz,
                             int32_t *ox, int32_t *oy, int32_t *oz)
{
    int32_t mean_mg[3] = { g_mean_q8[0] >> GRAV_MEAN_Q,
                           g_mean_q8[1] >> GRAV_MEAN_Q,
                           g_mean_q8[2] >> GRAV_MEAN_Q };
    int32_t m_mag = isqrt64((int64_t)mean_mg[0] * mean_mg[0]
                          + (int64_t)mean_mg[1] * mean_mg[1]
                          + (int64_t)mean_mg[2] * mean_mg[2]);
    int32_t t_mag = isqrt64((int64_t)G24_C_MG_X * G24_C_MG_X
                          + (int64_t)G24_C_MG_Y * G24_C_MG_Y
                          + (int64_t)G24_C_MG_Z * G24_C_MG_Z);
    if (m_mag < 100 || t_mag < 100) {
        *ox = gx; *oy = gy; *oz = gz;
        return;
    }
    int32_t f[3], t[3];
    const int32_t tc[3] = { G24_C_MG_X, G24_C_MG_Y, G24_C_MG_Z };
    for (int i = 0; i < 3; i++) {
        f[i] = (int32_t)(((int64_t)mean_mg[i] << DSP_Q) / m_mag);
        t[i] = (int32_t)(((int64_t)tc[i] << DSP_Q) / t_mag);
    }
    int32_t ax = (int32_t)(((int64_t)f[1] * t[2]
                          - (int64_t)f[2] * t[1]) >> DSP_Q);
    int32_t ay = (int32_t)(((int64_t)f[2] * t[0]
                          - (int64_t)f[0] * t[2]) >> DSP_Q);
    int32_t az = (int32_t)(((int64_t)f[0] * t[1]
                          - (int64_t)f[1] * t[0]) >> DSP_Q);
    int32_t s = isqrt64((int64_t)ax * ax + (int64_t)ay * ay
                      + (int64_t)az * az);          /* sin(theta), Q14 */
    int32_t c = (int32_t)(((int64_t)f[0] * t[0] + (int64_t)f[1] * t[1]
                         + (int64_t)f[2] * t[2]) >> DSP_Q);  /* cos, Q14 */
    int32_t g[3] = { gx, gy, gz };
    if (s < 16) {
        if (c >= 0) { *ox = gx; *oy = gy; *oz = gz; return; }
        /* Antiparallel: 180 deg about u, a unit vector perpendicular
         * to f. u = normalize(f x X) unless f is along X, else
         * u = normalize(f x Y). out = 2*u*(u.g) - g. */
        int64_t ux, uy, uz;
        if (f[0] < 14746 && f[0] > -14746) {
            ux = 0; uy = f[2]; uz = -f[1];
        } else {
            ux = -f[2]; uy = 0; uz = f[0];
        }
        int32_t um = isqrt64(ux * ux + uy * uy + uz * uz);
        if (um < 100) { *ox = gx; *oy = gy; *oz = gz; return; }
        int64_t dot = ((int64_t)ux * gx + (int64_t)uy * gy
                     + (int64_t)uz * gz) / um;      /* u.g, mg (u Q14/um) */
        /* u is Q14/um... dot above is (Q14*mg)/Q14 = mg. out[i] =
         * 2*u[i]*dot/um - g[i]: u[i]/um is the unit component. */
        *ox = (int32_t)((2 * ux * dot) / um) - gx;
        *oy = (int32_t)((2 * uy * dot) / um) - gy;
        *oz = (int32_t)((2 * uz * dot) / um) - gz;
        return;
    }
    /* k = axis / s (Q14 unit axis). R = I + s*K + (1-c)*K^2. */
    int32_t k[3] = { (int32_t)(((int64_t)ax << DSP_Q) / s),
                     (int32_t)(((int64_t)ay << DSP_Q) / s),
                     (int32_t)(((int64_t)az << DSP_Q) / s) };
    /* K^2 (Q14) = K*K; K = [[0,-kz,ky],[kz,0,-kx],[-ky,kx,0]]. */
    int32_t k2[3][3];
    int32_t K[3][3] = { { 0, -k[2], k[1] },
                        { k[2], 0, -k[0] },
                        { -k[1], k[0], 0 } };
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            int64_t sum = 0;
            for (int m = 0; m < 3; m++)
                sum += (int64_t)K[i][m] * K[m][j];
            k2[i][j] = (int32_t)(sum >> DSP_Q);
        }
    int32_t R[3][3];
    int32_t omc = DSP_Q_ONE - c;            /* 1 - cos(theta), Q14 */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            int64_t r = (i == j) ? DSP_Q_ONE : 0;
            r += ((int64_t)s * K[i][j]) >> DSP_Q;
            r += ((int64_t)omc * k2[i][j]) >> DSP_Q;
            R[i][j] = (int32_t)r;
        }
    int32_t o[3];
    for (int i = 0; i < 3; i++) {
        int64_t sum = 0;
        for (int j = 0; j < 3; j++)
            sum += (int64_t)R[i][j] * g[j];
        o[i] = (int32_t)(sum >> DSP_Q);
    }
    *ox = o[0]; *oy = o[1]; *oz = o[2];
}

/* ---------------------------------------------------------- window features */
bool features_compute(const collar_window_t *win, collar_features_t *out)
{
    const int n = FEATURES_WIN_SAMPLES;
    int32_t xm[FEATURES_WIN_SAMPLES], ym[FEATURES_WIN_SAMPLES],
            zm[FEATURES_WIN_SAMPLES], mag[FEATURES_WIN_SAMPLES];
    int64_t sx = 0, sy = 0, sz = 0;
    for (int i = 0; i < n; i++) {
        xm[i] = counts_to_mg(win->x[i]);
        ym[i] = counts_to_mg(win->y[i]);
        zm[i] = counts_to_mg(win->z[i]);
        sx += xm[i]; sy += ym[i]; sz += zm[i];
    }
    int32_t gx = (int32_t)(sx / n);   /* window-mean gravity, mg */
    int32_t gy = (int32_t)(sy / n);
    int32_t gz = (int32_t)(sz / n);
    int32_t gmag = isqrt64((int64_t)gx * gx + (int64_t)gy * gy + (int64_t)gz * gz);
    if (gmag < 100) return false;     /* no usable gravity vector */

    /* --- magnitude, mag_std, vedba, odba ------------------------------ */
    int64_t smag = 0, smag2 = 0, sved = 0, sodb = 0;
    for (int i = 0; i < n; i++) {
        int32_t m = isqrt64((int64_t)xm[i] * xm[i] + (int64_t)ym[i] * ym[i]
                          + (int64_t)zm[i] * zm[i]);
        mag[i] = m;
        smag += m;
        smag2 += (int64_t)m * m;
        int32_t dx = xm[i] - gx, dy = ym[i] - gy, dz = zm[i] - gz;
        int32_t v = isqrt64((int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz);
        sved += v;
        sodb += (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz);
    }
    /* float throughout (fix #9): double math pulls in the software
     * double library on the Cortex-M0 (no FPU) — sqrtf/atan2f keep
     * the single-precision path. Values are int32 mg until here, so
     * float has ample precision (24-bit mantissa vs ~12-bit data). */
    float mean_mag = (float)smag / (float)n;
    float var_mag = (float)smag2 / (float)n - mean_mag * mean_mag;
    out->mag_std = sqrtf(var_mag > 0.0f ? var_mag : 0.0f) / MG_PER_G;
    out->vedba = (float)sved / (float)n / MG_PER_G;
    out->odba = (float)sodb / (float)n / MG_PER_G;
    out->mag_mean = 0.0f;  /* not computed — tree never uses it */
    out->sma = 0.0f;

    /* --- posture: de-rotate into the canonical frame (fix #3) -------- */
    /* Minimal rotation R takes the running mean onto G24_C; apply it
     * to the window-mean gravity, then gnorm_* from the de-rotated
     * vector. Tilt is the angle between the RAW window gravity and
     * the median estimate (both collar-frame) — a rotation preserves
     * angles, so it is mount-invariant by construction. */
    int32_t dgx, dgy, dgz;
    derotate_gravity(gx, gy, gz, &dgx, &dgy, &dgz);
    int32_t dgmag = isqrt64((int64_t)dgx * dgx + (int64_t)dgy * dgy
                          + (int64_t)dgz * dgz);
    if (dgmag < 100) return false;  /* de-rotated gravity unusable */
    out->gnorm_x = (float)dgx / (float)dgmag;
    out->gnorm_y = (float)dgy / (float)dgmag;
    out->gnorm_z = (float)dgz / (float)dgmag;

    /* tilt = angle between window-mean g and the median estimate.
     * atan2(|g x ref|, g . ref) is the full 0..180 deg angle and is
     * stable at both ends (asin(|cross|) alone only gives the acute
     * 0..90 deg angle, which disagrees on windows where the collar
     * points away from the standing reference — e.g. cow4 window 47:
     * sim 132.8 deg, asin 47.2). The tree thresholds (4.9, 7.9 deg)
     * are far below 90 deg, so this never changes a classification;
     * it is fixed here for exactness. */
    int32_t med_mg[3] = { g_median_q8[0] >> GRAV_MEAN_Q,
                          g_median_q8[1] >> GRAV_MEAN_Q,
                          g_median_q8[2] >> GRAV_MEAN_Q };
    int64_t cx = (int64_t)gy * med_mg[2] - (int64_t)gz * med_mg[1];
    int64_t cy = (int64_t)gz * med_mg[0] - (int64_t)gx * med_mg[2];
    int64_t cz = (int64_t)gx * med_mg[1] - (int64_t)gy * med_mg[0];
    int64_t cross2 = cx * cx + cy * cy + cz * cz;
    int64_t dot = (int64_t)gx * med_mg[0] + (int64_t)gy * med_mg[1]
                + (int64_t)gz * med_mg[2];
    int32_t cross = isqrt64(cross2);   /* |g x ref|, mg^2 */
    out->tilt_deg = atan2f((float)cross, (float)dot) * 57.29578f;

    /* --- band fractions (Goertzel periodogram of mag) ----------------- */
    int32_t xw[FEATURES_WIN_SAMPLES];
    int32_t mag_mean_i = (int32_t)(smag / n);
    for (int i = 0; i < n; i++) {
        /* Detrend (remove the window mean — the sim removes the mean
         * via welch's detrend) and apply the Hann window, Q14. */
        int32_t d = mag[i] - mag_mean_i;
        xw[i] = (int32_t)(((int64_t)d * DSP_HANN125[i]) >> DSP_Q);
    }
    int64_t p_total = 0, p_rum = 0, p_hi3 = 0;
    for (int b = 0; b < DSP_GOERTZEL_NBINS; b++) {
        int k = DSP_GOERTZEL_K_MIN + b;
        int64_t p = goertzel_power(xw, n, DSP_GOERTZEL_COEFF[b]);
        p_total += p;
        if (k >= 8 && k <= 15) p_rum += p;   /* 0.8-1.5 Hz */
        if (k >= 30 && k <= 50) p_hi3 += p;  /* 3.0-5.0 Hz */
    }
    if (p_total <= 0) {
        out->rum_mag_frac = 0.0f;
        out->hi3_mag_frac = 0.0f;
    } else {
        out->rum_mag_frac = (float)p_rum / (float)p_total;
        out->hi3_mag_frac = (float)p_hi3 / (float)p_total;
    }
    out->rum_z_frac = 0.0f;
    out->hi3_z_frac = 0.0f;
    out->dom_freq_z = 0.0f;

    /* Peak counts. Thresholds are in mg x 16 (the filtered signals are
     * mg x 16): chew prominence 0.01 g = 10 mg, steps 0.05 g = 50 mg. */
    int idx[FEATURES_WIN_SAMPLES];
    int nchew = find_peaks(win->chew_bp, n, 6, 10 * 16, idx, FEATURES_WIN_SAMPLES);
    int nstep = find_peaks(win->step_bp, n, 6, 50 * 16, idx, FEATURES_WIN_SAMPLES);
    out->chew_peaks_min = (float)(nchew * 6);  /* 10 s window -> per minute */
    out->steps_min = (float)(nstep * 6);

    /* Update the running mean AFTER computing this window's features
     * (the window is judged against the pre-update state; one window
     * in 8192 is negligible). Mean EMA (shift 13, Q8 — see the state
     * note above). The median is updated per SAMPLE in
     * features_stream_push, not here. */
    {
        int32_t wv[3] = { gx, gy, gz };
        for (int a = 0; a < 3; a++)
            g_mean_q8[a] += ((wv[a] << GRAV_MEAN_Q) - g_mean_q8[a])
                            >> GRAV_MEAN_SHIFT;
    }

    return true;
}
