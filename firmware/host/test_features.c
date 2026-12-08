/* test_features.c — host test: the fixed-point feature pipeline vs the sim.
 *
 * Streams each cow's full 12.5 Hz .bin through features_stream_push()
 * (as the collar does from the FIFO) and calls features_compute() per
 * 10 s window. Compares the 11 tree features against the sim's expected
 * values (features_v44_12.5hz_10s.csv) on the kept windows only, and
 * runs the C tree on both the C features and the sim features, scoring
 * both against the true labels.
 *
 * Usage: ./test_features [data_dir]
 * Exit 0 if the C-feature tree tracks the sim-feature tree in-sample
 * within tolerance (acc / macro F1 +/- 0.02, rumination recall
 * +/- 0.05); otherwise exit 1. The per-feature error table is printed
 * regardless — it is the diagnostic, not the pass/fail. The held-out
 * check is host/check_loco.py on the c_features.csv this test writes
 * (orig-only sim LOCO reference 0.788 / 0.770 / 0.805 — see
 * check_loco.py for why the eval's augmented-training 0.817 / 0.776 /
 * 0.851 is NOT the reference for that check).
 *
 * Note: the first 6 windows of each cow are excluded from the error
 * stats (streaming-filter settling after reset) and reported separately.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "collar_features.h"
#include "tree.h"

#define NCOWS 6
static const char *COWS[NCOWS] = { "cow1", "cow2", "cow3", "cow4", "cow5", "cow6" };

/* Features compared, in sim CSV column order. */
static const char *FEAT_NAMES[11] = {
    "mag_std", "tilt_deg", "chew_peaks_min", "steps_min", "rum_mag_frac",
    "hi3_mag_frac", "vedba", "odba", "gnorm_x", "gnorm_y", "gnorm_z"
};

static float feat_get(const collar_features_t *f, int i)
{
    switch (i) {
    case 0: return f->mag_std;
    case 1: return f->tilt_deg;
    case 2: return f->chew_peaks_min;
    case 3: return f->steps_min;
    case 4: return f->rum_mag_frac;
    case 5: return f->hi3_mag_frac;
    case 6: return f->vedba;
    case 7: return f->odba;
    case 8: return f->gnorm_x;
    case 9: return f->gnorm_y;
    case 10: return f->gnorm_z;
    default: return 0.0f;
    }
}

/* ---- error stats per feature ---- */
typedef struct {
    double sum_abs, max_abs;
    double errs[8192];   /* enough for the largest kept set (751) */
    int n;
} errstat_t;

static void err_add(errstat_t *e, double err)
{
    if (e->n < 8192) e->errs[e->n] = err;
    e->sum_abs += err;
    if (err > e->max_abs) e->max_abs = err;
    e->n++;
}

static int cmp_dbl(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double err_p95(errstat_t *e)
{
    if (e->n == 0) return 0.0;
    qsort(e->errs, e->n, sizeof(double), cmp_dbl);
    return e->errs[(int)(0.95 * (e->n - 1))];
}

/* ---- minimal CSV reader for the expected file ---- */
#define MAXCOLS 32
static int col_index(char *hdr, const char *name)
{
    char *save = NULL;
    int i = 0;
    for (char *tok = strtok_r(hdr, ",\n", &save); tok; tok = strtok_r(NULL, ",\n", &save), i++)
        if (strcmp(tok, name) == 0) return i;
    return -1;
}

/* Parse one expected row: returns 0 on success. Fills feats[11] and
 * cls_out (0..3, or -1 for an unlabelled / out-of-map window). */
static int parse_row(char *line, int idx[11], int cls_col, float feats[11], int *cls_out)
{
    char *cols[MAXCOLS];
    int n = 0;
    /* strtok_r skips empty fields; the cls column can be empty, so split
     * manually to keep column positions. */
    char *p = line;
    while (n < MAXCOLS) {
        char *comma = strchr(p, ',');
        if (!comma) { cols[n++] = p; break; }
        *comma = '\0';
        cols[n++] = p;
        p = comma + 1;
    }
    if (n < 24) return -1;
    for (int i = 0; i < 11; i++) feats[i] = (float)atof(cols[idx[i]]);
    *cls_out = -1;
    if (cls_col >= 0 && cls_col < n && cols[cls_col][0]) {
        for (int c = 0; c < CLS_COUNT; c++)
            if (strcmp(cols[cls_col], tree_class_name((collar_class_t)c)) == 0)
                *cls_out = c;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "data";
    errstat_t err[11];
    errstat_t err_settle[11];
    memset(err, 0, sizeof(err));
    memset(err_settle, 0, sizeof(err_settle));

    /* Tree scoring: C features vs sim features, same windows, same labels. */
    int conf_c[4][4], conf_s[4][4];
    memset(conf_c, 0, sizeof(conf_c));
    memset(conf_s, 0, sizeof(conf_s));
    int n_scored = 0, n_windows = 0, n_kept = 0;

    /* Write the C features for every scored window so host/check_loco.py
     * can re-run the sim's LOCO protocol on them (the true held-out test). */
    char outpath[512];
    snprintf(outpath, sizeof(outpath), "%s/c_features.csv", dir);
    FILE *fout = fopen(outpath, "w");
    if (!fout) { fprintf(stderr, "cannot write %s\n", outpath); return 2; }
    fprintf(fout, "cow,window,cls");
    for (int i = 0; i < 11; i++) fprintf(fout, ",%s", FEAT_NAMES[i]);
    fprintf(fout, "\n");

    for (int ci = 0; ci < NCOWS; ci++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s.bin", dir, COWS[ci]);
        FILE *fb = fopen(path, "rb");
        if (!fb) { fprintf(stderr, "cannot open %s\n", path); return 2; }
        int32_t hdr[3];
        if (fread(hdr, sizeof(int32_t), 3, fb) != 3) { fprintf(stderr, "bad header %s\n", path); return 2; }
        int nw = hdr[0];
        int16_t *samples = malloc((size_t)nw * 125 * 3 * sizeof(int16_t));
        if (fread(samples, sizeof(int16_t), (size_t)nw * 125 * 3, fb) != (size_t)nw * 125 * 3) {
            fprintf(stderr, "short read %s\n", path); return 2;
        }
        fclose(fb);

        int32_t ref[3];
        snprintf(path, sizeof(path), "%s/%s.ref", dir, COWS[ci]);
        FILE *fr = fopen(path, "r");
        if (!fr || fscanf(fr, "%d %d %d", &ref[0], &ref[1], &ref[2]) != 3) {
            fprintf(stderr, "cannot read %s\n", path); return 2;
        }
        fclose(fr);

        /* Stream median (mg): seeds the tilt reference so the test
         * measures the converged behaviour (fix #3 — the collar's
         * median estimator converges on this value from the mean
         * seed in ~10 min). */
        int32_t med[3];
        snprintf(path, sizeof(path), "%s/%s.med", dir, COWS[ci]);
        FILE *fm = fopen(path, "r");
        if (!fm || fscanf(fm, "%d %d %d", &med[0], &med[1], &med[2]) != 3) {
            fprintf(stderr, "cannot read %s\n", path); return 2;
        }
        fclose(fm);

        snprintf(path, sizeof(path), "%s/%s.kept.txt", dir, COWS[ci]);
        FILE *fk = fopen(path, "r");
        if (!fk) { fprintf(stderr, "cannot open %s\n", path); return 2; }
        int *kept = malloc(sizeof(int) * (nw + 1));
        int nkept = 0;
        while (fscanf(fk, "%d", &kept[nkept]) == 1) nkept++;
        fclose(fk);

        snprintf(path, sizeof(path), "%s/%s.expected.csv", dir, COWS[ci]);
        FILE *fe = fopen(path, "r");
        if (!fe) { fprintf(stderr, "cannot open %s\n", path); return 2; }
        char line[4096];
        if (!fgets(line, sizeof(line), fe)) { fprintf(stderr, "empty %s\n", path); return 2; }
        int idx[11];
        for (int i = 0; i < 11; i++) {
            char hbuf[4096];
            strcpy(hbuf, line);
            idx[i] = col_index(hbuf, FEAT_NAMES[i]);
            if (idx[i] < 0) { fprintf(stderr, "column %s missing\n", FEAT_NAMES[i]); return 2; }
        }
        char hbuf[4096];
        strcpy(hbuf, line);
        int cls_col = col_index(hbuf, "cls");

        features_set_reference(ref);
        features_set_median(med);
        features_stream_reset();
        collar_window_t win;
        int wi = 0;        /* stream window index */
        int ki = 0;        /* kept-window index */
        int si = 0;        /* sample index in window */
        for (int w = 0; w < nw; w++) {
            for (int s = 0; s < 125; s++) {
                /* The .bin carries the chip's LEFT-JUSTIFIED counts
                 * (review B1); dw12_read_fifo() shifts >> 4 on the
                 * collar, so the test shifts here to mirror it.
                 * features_stream_push() and features_compute() take
                 * right-justified (12-bit) counts. */
                int16_t x = (int16_t)(samples[(w * 125 + s) * 3 + 0] >> 4);
                int16_t y = (int16_t)(samples[(w * 125 + s) * 3 + 1] >> 4);
                int16_t z = (int16_t)(samples[(w * 125 + s) * 3 + 2] >> 4);
                int32_t chew, step;
                features_stream_push(x, y, z, &chew, &step);
                win.x[s] = x; win.y[s] = y; win.z[s] = z;
                win.chew_bp[s] = chew; win.step_bp[s] = step;
            }
            bool is_kept = (ki < nkept && kept[ki] == w);
            if (is_kept) {
                if (!fgets(line, sizeof(line), fe)) { fprintf(stderr, "expected.csv short\n"); return 2; }
                float expf[11];
                int cls_true;
                if (parse_row(line, idx, cls_col, expf, &cls_true) != 0) {
                    fprintf(stderr, "parse error %s row %d\n", COWS[ci], ki); return 2;
                }
                collar_features_t cf;
                if (!features_compute(&win, &cf)) {
                    fprintf(stderr, "%s window %d: features_compute failed\n", COWS[ci], w);
                    return 2;
                }
                bool settle = (ki < 6);
                for (int i = 0; i < 11; i++) {
                    double e = fabs((double)feat_get(&cf, i) - (double)expf[i]);
                    if (settle) err_add(&err_settle[i], e);
                    else err_add(&err[i], e);
                }
                n_kept++;
                if (cls_true >= 0) {
                    collar_class_t pc = tree_classify(&cf);
                    collar_features_t sf;
                    memset(&sf, 0, sizeof(sf));
                    sf.mag_std = expf[0]; sf.tilt_deg = expf[1];
                    sf.chew_peaks_min = expf[2]; sf.steps_min = expf[3];
                    sf.rum_mag_frac = expf[4]; sf.hi3_mag_frac = expf[5];
                    sf.vedba = expf[6]; sf.odba = expf[7];
                    sf.gnorm_x = expf[8]; sf.gnorm_y = expf[9]; sf.gnorm_z = expf[10];
                    collar_class_t ps = tree_classify(&sf);
                    conf_c[cls_true][pc]++;
                    conf_s[cls_true][ps]++;
                    n_scored++;
                    fprintf(fout, "%s,%d,%s", COWS[ci], w,
                            tree_class_name((collar_class_t)cls_true));
                    for (int i = 0; i < 11; i++) fprintf(fout, ",%.6f", feat_get(&cf, i));
                    fprintf(fout, "\n");
                }
                ki++;
            }
            wi++;
            (void)si;
        }
        n_windows += nw;
        fclose(fe);
        free(samples);
        free(kept);
    }

    fclose(fout);

    printf("windows streamed: %d, kept (compared): %d, scored (4-class): %d\n",
           n_windows, n_kept, n_scored);
    printf("\nPer-feature absolute error vs the sim (kept windows, first 6 per cow excluded):\n");
    printf("%-16s %10s %10s %10s %10s\n", "feature", "mean_abs", "p95", "max", "sim_scale");
    static const double scale[11] = { 0.05, 10.0, 30.0, 30.0, 0.15, 0.10, 0.10, 0.30, 0.5, 0.5, 0.5 };
    for (int i = 0; i < 11; i++)
        printf("%-16s %10.4f %10.4f %10.4f %10.2f\n", FEAT_NAMES[i],
               err[i].n ? err[i].sum_abs / err[i].n : 0.0, err_p95(&err[i]),
               err[i].max_abs, scale[i]);
    printf("\nFirst 6 windows per cow (filter settling, %d windows):\n", err_settle[0].n);
    printf("%-16s %10s %10s\n", "feature", "mean_abs", "max");
    for (int i = 0; i < 11; i++)
        printf("%-16s %10.4f %10.4f\n", FEAT_NAMES[i],
               err_settle[i].n ? err_settle[i].sum_abs / err_settle[i].n : 0.0,
               err_settle[i].max_abs);

    /* Score both confusion matrices. The trees here are the POOLED tree
     * (trained on all 6 cows), so these are IN-SAMPLE numbers — the
     * held-out comparison is host/check_loco.py, which re-runs LOCO on
     * the C features written to c_features.csv. */
    double c_acc = 0, c_macro = 0, c_rum = 0;
    for (int which = 0; which < 2; which++) {
        int (*cf)[4] = which ? conf_s : conf_c;
        double f1s[4];
        int correct = 0, total = 0;
        printf("\n%s tree (C code, %s features) — pooled tree, in-sample:\n",
               which ? "Sim" : "C", which ? "sim float" : "fixed-point");
        printf("true\\pred   ");
        for (int c = 0; c < 4; c++) printf("%10s", tree_class_name((collar_class_t)c));
        printf("   recall\n");
        for (int t = 0; t < 4; t++) {
            int row = 0;
            for (int p = 0; p < 4; p++) row += cf[t][p];
            printf("%-10s ", tree_class_name((collar_class_t)t));
            for (int p = 0; p < 4; p++) printf("%10d", cf[t][p]);
            int tp = cf[t][t];
            int col = 0;
            for (int r = 0; r < 4; r++) col += cf[r][t];
            double prec = col ? (double)tp / col : 0.0;
            double rec = row ? (double)tp / row : 0.0;
            f1s[t] = (prec + rec > 0) ? 2 * prec * rec / (prec + rec) : 0.0;
            printf("   %.3f\n", rec);
            correct += tp; total += row;
        }
        double macro = 0;
        for (int t = 0; t < 4; t++) macro += f1s[t];
        macro /= 4;
        /* Rumination is class index 2 (CLS_RUMINATION); row 1 is eating.
         * (A row-index slip here previously printed eating's recall
         * 0.886 as "rumination recall" — caught by the platform review.) */
        int row_rum = 0;
        for (int p = 0; p < 4; p++) row_rum += cf[CLS_RUMINATION][p];
        double rum_r = row_rum ? (double)cf[CLS_RUMINATION][CLS_RUMINATION] / row_rum : 0.0;
        double acc = total ? (double)correct / total : 0.0;
        printf("accuracy %.3f  macro F1 %.3f  rumination recall %.3f\n", acc, macro, rum_r);
        if (which == 0) { c_acc = acc; c_macro = macro; c_rum = rum_r; }
        else {
            printf("\nC vs sim features (pooled tree, in-sample): "
                   "acc %.3f vs %.3f, macro F1 %.3f vs %.3f, rum R %.3f vs %.3f\n",
                   c_acc, acc, c_macro, macro, c_rum, rum_r);
            if (fabs(c_acc - acc) > 0.02 || fabs(c_macro - macro) > 0.02 || fabs(c_rum - rum_r) > 0.05) {
                printf("RESULT: FAIL — C-feature tree drifts from the sim-feature tree.\n");
                return 1;
            }
            printf("RESULT: PASS — C-feature tree tracks the sim-feature tree within tolerance.\n");
            printf("Held-out check: run host/check_loco.py on c_features.csv\n");
            printf("  (LOCO on C features vs the orig-only sim LOCO 0.788 / 0.770 / 0.805).\n");
        }
    }
    return 0;
}
