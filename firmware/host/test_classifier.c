/* test_classifier.c — the classifier end to end on sim data.
 *
 * Streams each cow's full 12.5 Hz .bin through classifier_feed_sample()
 * (the same path the collar takes from the FIFO), classifies every
 * 10 s window, and scores the kept windows against the sim's expected
 * labels (host/data/<cow>.expected.csv). Also drains one minute summary
 * per 6 windows and checks the class seconds sum to 60.
 *
 * Expected result: the same in-sample numbers as host/test_features.c
 * (retrained pooled tree: acc ~0.890, macro F1 ~0.87, rumination
 * recall ~0.89) — the classifier uses the identical features/tree
 * path, so any drift here means the accumulation layer changed the
 * classification. Exit 0 if within tolerance, 1 otherwise.
 *
 * Usage: ./test_classifier [data_dir]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "classifier.h"
#include "collar_features.h"
#include "tree.h"

#define NCOWS 6
static const char *COWS[NCOWS] = { "cow1", "cow2", "cow3", "cow4", "cow5", "cow6" };

static int col_index(char *hdr, const char *name)
{
    char *save = NULL;
    int i = 0;
    for (char *tok = strtok_r(hdr, ",\n", &save); tok;
         tok = strtok_r(NULL, ",\n", &save), i++)
        if (strcmp(tok, name) == 0) return i;
    return -1;
}

/* Parse the cls column of one expected row (manual split: the cls
 * column can be empty, and strtok_r would skip it). */
static int parse_cls(char *line, int cls_col)
{
    char *cols[32];
    int n = 0;
    char *p = line;
    while (n < 32) {
        char *comma = strchr(p, ',');
        if (!comma) { cols[n++] = p; break; }
        *comma = '\0';
        cols[n++] = p;
        p = comma + 1;
    }
    if (cls_col < 0 || cls_col >= n || !cols[cls_col][0]) return -1;
    for (int c = 0; c < CLS_COUNT; c++)
        if (strcmp(cols[cls_col], tree_class_name((collar_class_t)c)) == 0)
            return c;
    return -1;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "data";
    int conf[4][4];
    memset(conf, 0, sizeof(conf));
    int n_scored = 0, n_windows = 0, n_minutes = 0, n_bad_minutes = 0;
    int n_win_total = 0;

    for (int ci = 0; ci < NCOWS; ci++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s.bin", dir, COWS[ci]);
        FILE *fb = fopen(path, "rb");
        if (!fb) { fprintf(stderr, "cannot open %s\n", path); return 2; }
        int32_t hdr[3];
        if (fread(hdr, sizeof(int32_t), 3, fb) != 3) { fprintf(stderr, "bad header %s\n", path); return 2; }
        int nw = hdr[0];
        int16_t *samples = malloc((size_t)nw * 125 * 3 * sizeof(int16_t));
        if (fread(samples, sizeof(int16_t), (size_t)nw * 125 * 3, fb)
                != (size_t)nw * 125 * 3) {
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
        char hbuf[4096];
        strcpy(hbuf, line);
        int cls_col = col_index(hbuf, "cls");

        classifier_init();
        classifier_set_reference(ref);
        features_set_median(med);
        int ki = 0;
        for (int w = 0; w < nw; w++) {
            collar_class_t done_cls = CLS_RESTING;
            bool done = false;
            for (int s = 0; s < 125; s++) {
                /* Left-justified .bin (review B1): shift >> 4 to
                 * mirror dw12_read_fifo() before feeding. */
                int16_t x = (int16_t)(samples[(w * 125 + s) * 3 + 0] >> 4);
                int16_t y = (int16_t)(samples[(w * 125 + s) * 3 + 1] >> 4);
                int16_t z = (int16_t)(samples[(w * 125 + s) * 3 + 2] >> 4);
                if (classifier_feed_sample(x, y, z, &done_cls)) done = true;
            }
            if (!done) {
                fprintf(stderr, "%s window %d: no window completed\n",
                        COWS[ci], w);
                return 2;
            }
            n_win_total++;
            if (ki < nkept && kept[ki] == w) {
                if (!fgets(line, sizeof(line), fe)) {
                    fprintf(stderr, "expected.csv short\n"); return 2;
                }
                int cls_true = parse_cls(line, cls_col);
                if (cls_true >= 0) {
                    conf[cls_true][done_cls]++;
                    n_scored++;
                }
                ki++;
            }
            minute_summary_t m;
            if (classifier_minute_summary(&m)) {
                int sum = m.eat_s + m.rum_s + m.rest_s + m.walk_s;
                if (sum != 60) n_bad_minutes++;
                n_minutes++;
            }
            (void)n_windows;
        }
        fclose(fe);
        free(samples);
        free(kept);
    }

    printf("windows classified: %d, scored (4-class kept): %d\n",
           n_win_total, n_scored);
    printf("minute summaries: %d, with class-seconds != 60: %d\n",
           n_minutes, n_bad_minutes);
    printf("true\\pred   ");
    for (int c = 0; c < 4; c++) printf("%10s", tree_class_name((collar_class_t)c));
    printf("   recall\n");
    double f1s[4];
    int correct = 0, total = 0;
    for (int t = 0; t < 4; t++) {
        int row = 0;
        for (int p = 0; p < 4; p++) row += conf[t][p];
        printf("%-10s ", tree_class_name((collar_class_t)t));
        for (int p = 0; p < 4; p++) printf("%10d", conf[t][p]);
        int tp = conf[t][t];
        int col = 0;
        for (int r = 0; r < 4; r++) col += conf[r][t];
        double prec = col ? (double)tp / col : 0.0;
        double rec = row ? (double)tp / row : 0.0;
        f1s[t] = (prec + rec > 0) ? 2 * prec * rec / (prec + rec) : 0.0;
        printf("   %.3f\n", rec);
        correct += tp; total += row;
    }
    double macro = (f1s[0] + f1s[1] + f1s[2] + f1s[3]) / 4.0;
    double acc = total ? (double)correct / total : 0.0;
    int rum_row = conf[2][0] + conf[2][1] + conf[2][2] + conf[2][3];
    double rum_r = rum_row ? (double)conf[2][2] / rum_row : 0.0;
    /* NOTE: class index 2 is rumination only if the enum order matches
     * tree_class_name("rumination") == 2 — verified by the printout
     * above; the row used here is the "rumination" row. */
    printf("accuracy %.3f  macro F1 %.3f  rumination recall %.3f\n",
           acc, macro, rum_r);
    printf("(test_features in-sample reference: acc 0.895, macro F1 0.877, rum R 0.891)\n");

    int fail = 0;
    if (n_bad_minutes != 0) {
        printf("FAIL: %d minute summaries do not sum to 60 s\n", n_bad_minutes);
        fail = 1;
    }
    if (acc < 0.895 - 0.02 || acc > 0.895 + 0.02) {
        printf("FAIL: accuracy %.3f outside 0.895 +/- 0.02\n", acc);
        fail = 1;
    }
    if (rum_r < 0.891 - 0.05 || rum_r > 0.891 + 0.05) {
        printf("FAIL: rumination recall %.3f outside 0.891 +/- 0.05\n", rum_r);
        fail = 1;
    }
    if (!fail) printf("RESULT: PASS — classifier matches test_features\n");
    else printf("RESULT: FAIL\n");
    return fail ? 1 : 0;
}
