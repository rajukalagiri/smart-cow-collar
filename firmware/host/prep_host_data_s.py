#!/usr/bin/env python3
"""Regenerate the host-test expected data for the RETRAINED tree
(fix #3, variant S).

Reads the variant-S identity-mount feature frames from the eval
cache (eval_rotated.build_streams, same code/seeds as the model
selection) and writes, per cow:
  data/<cow>.expected.csv — the S feature values (gnorm_* from the
    de-rotated window gravity, tilt_deg vs the stream median) + cls.
    Same columns as the old expected.csv (test_features reads by
    column name); 'window' is added, 'asleep_frac' is dropped
    (the S frames do not carry it).
  data/<cow>.med — the stream median gravity (mg, int32), the tilt
    reference the host test seeds via features_set_median() so it
    measures the CONVERGED behaviour (the collar's median estimator
    converges on this value from the mean seed over the first day).
  data/<cow>.ref — the TRUE stream mean gravity (mg, int32), the
    de-rotation anchor seed the host test passes to
    features_set_reference() so it measures the CONVERGED behaviour.
    (CORRECTED 2026-12-01: prep_host_data.py wrote .ref as the OLD
    unsupervised MEDIAN ref — the median over the feature-CSV
    windows' gravity, e.g. cow2 (-30,986,264) mg vs the true stream
    mean (0,938,339) mg, a ~92 mg error. Seeding the running mean
    with that biased the C de-rotation, put a systematic -0.03..-0.06
    error on gnorm_y, and flipped 71/221 rumination windows to
    resting at tree node 2 (gnorm_y <= 0.9037) even after the tilt
    fix. The collar's running mean converges on the true stream
    mean over ~24 h in the field; the host test seeds it directly
    so it measures the converged behaviour, exactly as it does for
    the median.)
The .bin (left-justified raw samples) is UNCHANGED — written by
prep_host_data.py and the same for the old and new features.

Usage: python3 prep_host_data_s.py (run from host/)
"""
import os, sys
import numpy as np
import pandas as pd

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import eval_rotated as ev

OUT = os.path.join(HERE, "data")


def main():
    orig, _aug, _test, canon = ev.build_streams(0, 0, "S", ev.CACHE)
    for cow in ev.COWS:
        a_dec, lab = ev.load_cow_12hz(cow)
        med_mg = [int(round(float(v) * 1000.0))
                  for v in np.median(a_dec, axis=0)]
        with open(os.path.join(OUT, f"{cow}.med"), "w") as f:
            f.write(f"{med_mg[0]} {med_mg[1]} {med_mg[2]}\n")
        # True stream mean — the de-rotation anchor seed (see the
        # module docstring: the old .ref was the unsupervised median
        # ref, NOT the mean, and biased the C de-rotation by ~90 mg).
        mean_mg = [int(round(float(v) * 1000.0))
                   for v in np.mean(a_dec, axis=0)]
        with open(os.path.join(OUT, f"{cow}.ref"), "w") as f:
            f.write(f"{mean_mg[0]} {mean_mg[1]} {mean_mg[2]}\n")
        df = orig[cow]
        kept = [int(x) for x in
                open(os.path.join(OUT, f"{cow}.kept.txt")).read().split()]
        assert list(df["window"].values) == kept, \
            f"{cow}: S frame windows != kept.txt"
        df.to_csv(os.path.join(OUT, f"{cow}.expected.csv"), index=False)
        print(f"  {cow}: {len(df)} windows, median_mg={med_mg}")
    print("wrote data/<cow>.expected.csv (variant S) and data/<cow>.med")


if __name__ == "__main__":
    main()
