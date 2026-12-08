#!/usr/bin/env python3
"""LOCO check on the C features (host/test_features.c output).

Re-runs the sim's leave-one-cow-out protocol with the SAME tree
hyperparameters as the shipped tree (max_depth=6, min_samples_leaf=20,
class_weight='balanced' — fix #3, variant S) on the fixed-point C
features, and compares against the sim's held-out numbers ON THE SAME
PROTOCOL:
  tree acc 0.788, macro F1 0.770, rumination recall 0.805
  (orig-only LOCO: train on the 5 other cows' ORIGINAL windows,
  test on the held-out cow's original windows).

REFERENCE WARNING (corrected 2026-12-01): an earlier version of this
file compared against the eval's tree_unrotated (0.817 / 0.776 /
0.851, eval_rotated_results_S_loco_balanced.json) — but that number
trains on orig + 8 AUGMENTED mounts per cow (9x the data), while
this check trains on orig windows only. The augmented-training
reference is worth ~4-5 points of rumination recall (orig-only sim
LOCO is 0.805, not 0.851), so comparing against it made the check
fail on a 3-window difference (C 175/221 vs sim 178/221 correct
rumination windows). The fair reference is the orig-only sim LOCO
above, recomputed 2026-12-01 with the same hyperparameters and
folds (per-fold rumination recall: cow1 0.000 n=7, cow2 0.941
n=102, cow3 0.980 n=50, cow4 0.532 n=62; cow5/cow6 have no
rumination windows). The SHIPPED tree is trained on orig+aug like
the eval, so ITS honest held-out estimate is still the eval's
0.817 / 0.776 / 0.851 (unrotated) and 0.808 / 0.764 / 0.830
(rotated) — this check only verifies the C FEATURES do not degrade
the pipeline relative to sim features on the same protocol.
This is the honest held-out test of the on-collar pipeline: the pooled
tree's in-sample accuracy (~0.890) is NOT a held-out number.

Usage: python3 check_loco.py [c_features.csv] [--ref acc,macro_f1,rum_R]
Default reference is the unrotated orig-only sim LOCO
(0.788 / 0.770 / 0.805). For rotated data pass the rotated sim LOCO
on the same protocol, e.g. mounts 0-4: --ref 0.801,0.764,0.805.
Exit 0 if within tolerance (+/-0.03 acc / macro F1, +/-0.05 rum R).
"""
import sys
import argparse

import numpy as np
import pandas as pd
try:
    from sklearn.tree import DecisionTreeClassifier
except ImportError:
    print("check_loco.py needs scikit-learn, which system python3 does not have.")
    print("Create a venv (see README.md) and re-run with it:")
    print("  python3 -m venv ~/workspace/.loco-venv")
    print("  ~/workspace/.loco-venv/bin/pip install numpy pandas scikit-learn")
    print("  make run LOCO_PY=~/workspace/.loco-venv/bin/python")
    sys.exit(2)

FEATS = ["mag_std", "tilt_deg", "chew_peaks_min", "steps_min", "rum_mag_frac",
         "hi3_mag_frac", "vedba", "odba", "gnorm_x", "gnorm_y", "gnorm_z"]
CLASSES = ["eating", "rumination", "resting", "walking"]

def prf(y_true, y_pred):
    out = {}
    for c in CLASSES:
        tp = ((y_pred == c) & (y_true == c)).sum()
        fp = ((y_pred == c) & (y_true != c)).sum()
        fn = ((y_pred != c) & (y_true == c)).sum()
        p = tp / (tp + fp) if tp + fp else 0.0
        r = tp / (tp + fn) if tp + fn else 0.0
        out[c] = (p, r, 2 * p * r / (p + r) if p + r else 0.0)
    return out

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("path", nargs="?", default="data/c_features.csv")
    ap.add_argument("--ref", default="0.788,0.770,0.805",
                    help="reference acc,macro_f1,rumination_R "
                         "(default: unrotated orig-only sim LOCO)")
    args = ap.parse_args()
    ref_acc, ref_macro, ref_rum = (float(v) for v in args.ref.split(","))
    path = args.path
    df = pd.read_csv(path)
    X = df[FEATS].values
    y = df["cls"].values
    cows = sorted(df.cow.unique())
    preds, trues = [], []
    for tc in cows:
        tr = (df.cow != tc).values
        te = (df.cow == tc).values
        m = DecisionTreeClassifier(max_depth=6, min_samples_leaf=20,
                                   random_state=0, class_weight="balanced")
        m.fit(X[tr], y[tr])
        preds.append(m.predict(X[te]))
        trues.append(y[te])
    yp = np.concatenate(preds)
    yt = np.concatenate(trues)
    d = prf(yt, yp)
    macro = float(np.mean([d[c][2] for c in CLASSES]))
    acc = float((yt == yp).mean())
    print(f"LOCO on C features: acc={acc:.3f} macro_f1={macro:.3f} "
          f"rumination_R={d['rumination'][1]:.3f}")
    for c in CLASSES:
        p, r, f = d[c]
        print(f"  {c:11s} P={p:.3f} R={r:.3f} F1={f:.3f}")
    print(f"sim held-out reference: acc={ref_acc:.3f} "
          f"macro_f1={ref_macro:.3f} rumination_R={ref_rum:.3f}")
    ok = (abs(acc - ref_acc) <= 0.03 and abs(macro - ref_macro) <= 0.03
          and abs(d["rumination"][1] - ref_rum) <= 0.05)
    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
