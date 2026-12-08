#!/usr/bin/env python3
"""Generate ROTATED host-test data for the C-side rotated evaluation
(fix #3): the same test mounts the sim eval uses, so the C pipeline
is measured on the same virtual herd.

For each test mount index m in 0..N_ROT-1 and each cow, writes
  data_rot{m}/<cow>.bin           — the rotated stream, left-justified
                                    DW12 counts (x16), as the chip outputs
  data_rot{m}/<cow>.ref           — the rotated stream's TRUE mean (mg),
                                    the de-rotation anchor seed
  data_rot{m}/<cow>.med           — the rotated stream's median (mg),
                                    the tilt-reference seed
  data_rot{m}/<cow>.kept.txt      — same window indices as unrotated
                                    (rotation does not change labels)
  data_rot{m}/<cow>.expected.csv  — variant-S sim features for the
                                    rotated stream (stream_features,
                                    same code as the eval)

Mounts are sampled EXACTLY as eval_rotated.build_streams does:
rng_test = default_rng(SEED_MOUNTS), cows in COWS order, 20 mounts
per cow, sample_mount() per mount — the full 6x20 sequence is
replayed and mounts 0..N_ROT-1 kept, so mount m here IS mount m of
the eval's virtual herd (same R, gain, bias). The sim features are
RECOMPUTED from the raw streams (stream_features), not read from
the eval's pickle cache.

The C test measures the CONVERGED behaviour on each rotated stream
(mean/median seeded from that stream's own statistics, as for the
unrotated data). Run test_features on each data_rot{m}/ dir, then
pool the c_features.csv files (cow column stays the REAL cow, so
check_loco.py's LOCO holds out a whole real cow, all its mounts)
and run check_loco.py with the rotated sim reference (see
README/FIX_LOG for the numbers).

Usage: python3 prep_host_data_rotated.py [N_ROT]   (default 5)
"""
import os
import struct
import sys

import numpy as np
import pandas as pd

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import eval_rotated as ev
import rot_utils as ru
import simulate as s1

LSB = 4.0 / 4096.0  # 0.977 mg
WIN = 125
N_TEST = 20  # mounts per cow in the eval's virtual herd


def write_bin(path, a_m):
    """Left-justified DW12 counts (x16), exactly as prep_host_data.py."""
    q12 = np.clip(np.round(a_m / LSB), -2048, 2047).astype(np.int32)
    q = (q12 * 16).astype(np.int16)
    nw = len(q) // WIN
    q = q[:nw * WIN]
    with open(path, "wb") as f:
        f.write(struct.pack("<iii", nw, WIN, 3))
        f.write(q.astype("<i2").tobytes())
    return nw


def main():
    n_rot = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    assert 1 <= n_rot <= N_TEST, f"N_ROT must be 1..{N_TEST}"

    # Replay the eval's test-mount RNG exactly (cows in order, 20
    # mounts per cow) and keep mounts 0..n_rot-1 per cow.
    rng_test = np.random.default_rng(ru.SEED_MOUNTS)
    mounts = {cow: [] for cow in ev.COWS}
    raw = {}
    for cow in ev.COWS:
        a, lab = ev.load_cow_12hz(cow)
        raw[cow] = (a, lab)
    for cow in ev.COWS:
        a, _lab = raw[cow]
        for i in range(N_TEST):
            R, gain, bias = ru.sample_mount(rng_test)
            if i < n_rot:
                mounts[cow].append((R, gain, bias))

    # Canonical constants, as in build_streams (pooled UNROTATED means).
    canon = {
        "mean": np.mean([a.mean(axis=0) for a, _ in raw.values()], axis=0),
        "ref": np.mean([np.median(a, axis=0) for a, _ in raw.values()],
                       axis=0),
    }
    print(f"G24_CANON mean (g): {np.round(canon['mean'], 4)}")

    for m in range(n_rot):
        outdir = os.path.join(HERE, f"data_rot{m}")
        os.makedirs(outdir, exist_ok=True)
        for cow in ev.COWS:
            a, lab = raw[cow]
            R, gain, bias = mounts[cow][m]
            a_m = s1.quantise_dw12(ru.apply_mount(a, R, gain, bias))
            nw = write_bin(os.path.join(outdir, f"{cow}.bin"), a_m)
            mean_mg = [int(round(float(v) * 1000.0))
                       for v in np.mean(a_m, axis=0)]
            med_mg = [int(round(float(v) * 1000.0))
                      for v in np.median(a_m, axis=0)]
            with open(os.path.join(outdir, f"{cow}.ref"), "w") as f:
                f.write(f"{mean_mg[0]} {mean_mg[1]} {mean_mg[2]}\n")
            with open(os.path.join(outdir, f"{cow}.med"), "w") as f:
                f.write(f"{med_mg[0]} {med_mg[1]} {med_mg[2]}\n")
            kept = ev.kept_indices(lab)
            with open(os.path.join(outdir, f"{cow}.kept.txt"), "w") as f:
                f.write(" ".join(str(k) for k in kept))
            df = ev.stream_features(a_m, lab, cow, canon, "split", False)
            assert list(df["window"].values) == kept, \
                f"{cow} mount {m}: S frame windows != kept.txt"
            df.to_csv(os.path.join(outdir, f"{cow}.expected.csv"),
                      index=False)
            print(f"  rot{m} {cow}: {nw} windows, mean_mg={mean_mg} "
                  f"median_mg={med_mg} gain={gain:.3f}")
        print(f"wrote data_rot{m}/")


if __name__ == "__main__":
    main()
