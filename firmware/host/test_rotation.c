/* test_rotation.c — de-rotation unit test (fix #3).
 *
 * The collar de-rotates each window's mean gravity into the canonical
 * frame (G24_C) using the 24 h running mean as the anchor. This test
 * checks the fixed-point de-rotation directly, with NO sim data:
 *   - seed the running mean AND the median with a KNOWN rotated
 *     gravity vector (G24_C rotated by a mount rotation R),
 *   - stream windows of constant samples at that same gravity,
 *   - the de-rotated window gravity must come back as G24_C, i.e.
 *     gnorm_* == G24_C / |G24_C| within 0.02, and tilt_deg ~ 0
 *     (window gravity == tilt reference).
 * Two mounts are tried (a gentle one and a steep one). A wrong
 * rotation (or a missing de-rotation) fails this test by a wide
 * margin: without de-rotation the gnorm error is ~0.3-0.5.
 * Exit 0 on pass, 1 on any failure.
 */
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include "collar_features.h"
#include "collar_cal.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

#define DEG (3.14159265358979323846 / 180.0)

/* R = Rz(yaw) @ Ry(pitch) @ Rx(roll), as in host/rot_utils.py. */
static void mount_rot(double roll_deg, double pitch_deg, double yaw_deg,
                      double R[3][3])
{
    double cr = cos(roll_deg * DEG), sr = sin(roll_deg * DEG);
    double cp = cos(pitch_deg * DEG), sp = sin(pitch_deg * DEG);
    double cy = cos(yaw_deg * DEG), sy = sin(yaw_deg * DEG);
    /* Rx */
    double rx[3][3] = {{1, 0, 0}, {0, cr, -sr}, {0, sr, cr}};
    /* Ry */
    double ry[3][3] = {{cp, 0, sp}, {0, 1, 0}, {-sp, 0, cp}};
    /* Rz */
    double rz[3][3] = {{cy, -sy, 0}, {sy, cy, 0}, {0, 0, 1}};
    /* tmp = Ry @ Rx; R = Rz @ tmp */
    double tmp[3][3];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            tmp[i][j] = 0;
            for (int k = 0; k < 3; k++) tmp[i][j] += ry[i][k] * rx[k][j];
        }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            R[i][j] = 0;
            for (int k = 0; k < 3; k++) R[i][j] += rz[i][k] * tmp[k][j];
        }
}

static void run_mount(const char *name, double roll, double pitch,
                      double yaw)
{
    /* Canonical target (mg) and its unit vector. */
    double g24[3] = { (double)G24_C_MG_X, (double)G24_C_MG_Y,
                      (double)G24_C_MG_Z };
    double n24 = sqrt(g24[0] * g24[0] + g24[1] * g24[1] + g24[2] * g24[2]);
    double u24[3] = { g24[0] / n24, g24[1] / n24, g24[2] / n24 };
    /* Rotated gravity: what the collar sees on this mount. */
    double R[3][3];
    double m_rot[3] = { 0, 0, 0 };
    int32_t ref_mg[3];
    int16_t cx, cy, cz;
    collar_window_t win;
    collar_features_t feat;
    int32_t chew, step;

    mount_rot(roll, pitch, yaw, R);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) m_rot[i] += R[i][j] * g24[j];
    for (int a = 0; a < 3; a++) ref_mg[a] = (int32_t)lround(m_rot[a]);

    /* Seed the running mean + median at the rotated gravity (the
     * converged state: the collar has been on this mount for a day). */
    features_set_reference(ref_mg);
    features_set_median(ref_mg);
    features_stream_reset();

    /* Constant-gravity window at the rotated gravity. Counts =
     * mg / 0.977 (DW12_LSB_MG_X1000). */
    cx = (int16_t)lround(m_rot[0] * 1000.0 / 977.0);
    cy = (int16_t)lround(m_rot[1] * 1000.0 / 977.0);
    cz = (int16_t)lround(m_rot[2] * 1000.0 / 977.0);
    for (int i = 0; i < FEATURES_WIN_SAMPLES; i++) {
        win.x[i] = cx;
        win.y[i] = cy;
        win.z[i] = cz;
        features_stream_push(cx, cy, cz, &chew, &step);
        win.chew_bp[i] = chew;
        win.step_bp[i] = step;
    }
    CHECK(features_compute(&win, &feat), "%s: window computes", name);
    CHECK(fabs(feat.gnorm_x - u24[0]) < 0.02,
          "%s: gnorm_x %.4f vs %.4f", name, feat.gnorm_x, u24[0]);
    CHECK(fabs(feat.gnorm_y - u24[1]) < 0.02,
          "%s: gnorm_y %.4f vs %.4f", name, feat.gnorm_y, u24[1]);
    CHECK(fabs(feat.gnorm_z - u24[2]) < 0.02,
          "%s: gnorm_z %.4f vs %.4f", name, feat.gnorm_z, u24[2]);
    CHECK(feat.tilt_deg < 1.0,
          "%s: tilt %.3f deg (want < 1)", name, feat.tilt_deg);
    printf("%s: gnorm=(%.4f, %.4f, %.4f) tilt=%.3f deg\n", name,
           feat.gnorm_x, feat.gnorm_y, feat.gnorm_z, feat.tilt_deg);
}

int main(void)
{
    run_mount("gentle roll20/pitch10/yaw-10", 20.0, 10.0, -10.0);
    run_mount("steep roll-35/pitch-5/yaw25", -35.0, -5.0, 25.0);

    if (failures == 0) printf("RESULT: PASS — rotation\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
