/* test_shift.c — the B1 fail-without-shift test, end to end.
 *
 * Takes cow2 window 752 (a kept rumination window, labelled_frac
 * 0.896) from host/data/cow2.bin — LEFT-JUSTIFIED counts, exactly
 * as the chip outputs them — and feeds it through the MOCK DW12
 * (stub_dw12_load_fifo_samples -> dw12_read_fifo -> the >>4 shift
 * -> classifier_feed_sample), in 31-sample bursts like the collar.
 * The window must classify as RUMINATION.
 *
 * The classifier's band-pass filters need settle time, so the 7
 * preceding windows (745-751) are streamed first and only the
 * class of window 752 is asserted — the same settle rule
 * test_features.c uses (it skips the first 6 windows).
 *
 * Window choice matters: the tree misses a few rumination windows
 * (in-sample rumination recall 0.891; cow2 w247-251 and w755 are
 * missed even in a full-stream run). w752 is verified correct in
 * the full-stream run; re-verify it if the tree is retrained.
 * CONTROL (proves the test fails without the shift): the same
 * window fed STRAIGHT to the classifier with the left-justified
 * counts (as if dw12_read_fifo() had no >>4) must NOT classify as
 * rumination — 16x gravity is not a cow. If either assertion
 * flips, the shift (or the test) is broken.
 *
 * Usage: ./test_shift data
 * Exit 0 on pass, 1 on any failure. The expected class was verified
 * against the shipped tree (in-sample rumination recall 0.891);
 * re-verify it if the tree is retrained (see README FIX_LOG).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "dw12.h"
#include "i2c_bb.h"
#include "classifier.h"
#include "hal_stub.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

/* cow2 window 752 (kept index in cow2.expected.csv, true class
 * rumination, labelled_frac 0.896); the 7 preceding windows are
 * streamed first for filter settle. */
#define START_WINDOW 745
#define TEST_WINDOW 752
#define N_WINDOWS (TEST_WINDOW - START_WINDOW + 1)
#define WIN_SAMPLES 125
#define BURST 31

int main(int argc, char **argv)
{
    const char *dir = (argc > 1) ? argv[1] : "data";
    char path[512];
    int16_t samples[N_WINDOWS * WIN_SAMPLES * 3];
    int32_t ref[3];

    /* ---- read the windows + reference ---- */
    snprintf(path, sizeof(path), "%s/cow2.bin", dir);
    FILE *fb = fopen(path, "rb");
    if (!fb) { fprintf(stderr, "cannot open %s\n", path); return 2; }
    int32_t hdr[3];
    if (fread(hdr, sizeof(int32_t), 3, fb) != 3) return 2;
    if (hdr[0] <= TEST_WINDOW) {
        fprintf(stderr, "cow2.bin has %d windows, need %d\n",
                (int)hdr[0], TEST_WINDOW + 1);
        return 2;
    }
    if (fseek(fb, (long)(3 * sizeof(int32_t)
                         + (size_t)START_WINDOW * WIN_SAMPLES * 3
                         * sizeof(int16_t)), SEEK_SET) != 0)
        return 2;
    if (fread(samples, sizeof(int16_t), N_WINDOWS * WIN_SAMPLES * 3, fb)
        != N_WINDOWS * WIN_SAMPLES * 3)
        return 2;
    fclose(fb);
    snprintf(path, sizeof(path), "%s/cow2.ref", dir);
    FILE *fr = fopen(path, "r");
    if (!fr || fscanf(fr, "%d %d %d", &ref[0], &ref[1], &ref[2]) != 3) {
        fprintf(stderr, "cannot read %s\n", path);
        return 2;
    }
    fclose(fr);

    /* ---- WITH the shift: through the mock DW12 ---- */
    {
        stub_reset();
        if (i2c_bb_init() != 0 || dw12_init() != 0) {
            printf("FAIL: DW12 init failed\n");
            return 1;
        }
        classifier_init();
        classifier_set_reference(ref);
        collar_class_t done_cls = CLS_RESTING;
        collar_class_t last_cls = CLS_RESTING;
        int n_done = 0;
        int fed = 0;
        while (fed < N_WINDOWS * WIN_SAMPLES) {
            int n = N_WINDOWS * WIN_SAMPLES - fed;
            if (n > BURST) n = BURST;
            /* Loader takes 12-bit values and left-justifies them
             * (as the chip does); the .bin is already left-justified,
             * so shift it back to 12-bit first. */
            int16_t lx[BURST], ly[BURST], lz[BURST];
            for (int i = 0; i < n; i++) {
                lx[i] = (int16_t)(samples[(fed + i) * 3 + 0] >> 4);
                ly[i] = (int16_t)(samples[(fed + i) * 3 + 1] >> 4);
                lz[i] = (int16_t)(samples[(fed + i) * 3 + 2] >> 4);
            }
            stub_dw12_load_fifo_samples(lx, ly, lz, (uint8_t)n);
            int16_t x[BURST], y[BURST], z[BURST];
            if (dw12_read_fifo(x, y, z, (uint8_t)n) != 0) {
                printf("FAIL: dw12_read_fifo failed at burst %d\n", fed);
                return 1;
            }
            for (int i = 0; i < n; i++) {
                if (classifier_feed_sample(x[i], y[i], z[i], &done_cls)) {
                    last_cls = done_cls;
                    n_done++;
                }
            }
            fed += n;
        }
        CHECK(n_done == N_WINDOWS,
              "DW12 path completed %d windows (want %d)", n_done, N_WINDOWS);
        CHECK(last_cls == CLS_RUMINATION,
              "WITH shift: cow2 w752 -> %s (want rumination)",
              tree_class_name(last_cls));
    }

    /* ---- WITHOUT the shift: left-justified counts straight in ---- */
    {
        classifier_init();
        classifier_set_reference(ref);
        collar_class_t done_cls = CLS_RESTING;
        collar_class_t last_cls = CLS_RESTING;
        int n_done = 0;
        for (int s = 0; s < N_WINDOWS * WIN_SAMPLES; s++) {
            /* NO >>4: the 16x counts go straight to the classifier. */
            if (classifier_feed_sample(samples[s * 3 + 0],
                                       samples[s * 3 + 1],
                                       samples[s * 3 + 2], &done_cls)) {
                last_cls = done_cls;
                n_done++;
            }
        }
        CHECK(n_done == N_WINDOWS,
              "no-shift path completed %d windows (want %d)",
              n_done, N_WINDOWS);
        CHECK(last_cls != CLS_RUMINATION,
              "WITHOUT shift: cow2 w752 -> %s (must NOT be rumination)",
              tree_class_name(last_cls));
        printf("no-shift control class: %s\n", tree_class_name(last_cls));
    }

    if (failures == 0) printf("RESULT: PASS — shift (B1 end to end)\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
