#!/usr/bin/env python3
"""Rotated-mount evaluation for the v4.4 firmware fix round (fix #3).

Builds a virtual herd from the 6 real Zenodo cows: each cow gets
N_TEST_MOUNTS random mounts (roll N(0,20deg), pitch/yaw N(0,10deg),
gain +/-15%, bias +/-20 mg), exactly Grok's 1,000-cow recipe at
smaller scale (6 cows x 20 mounts = 120 virtual cows). Each virtual
cow is classified with the collar's de-rotation (24 h gravity mean
-> canonical frame) and a model trained on mount-augmented data.

Models compared (all depth-6, min_samples_leaf=20):
  tree        single tree (what ships today)
  forest10    10-tree forest (the spec's on-collar forest)
  forest10f   10-tree forest, max_features=None
  forest300   300-tree forest (accuracy ceiling, NOT shippable)
Baseline: the shipped tree (old features, per-cow unsupervised ref,
no de-rotation, no augmentation) on the same rotated herd.

Protocols (all LOCO over the 6 real cows):
  rotated    train on 5 cows (original + N_AUGMENT mounts each),
             test on the held-out cow's 20 mounts.
  unrotated  same training, test on the held-out cow as recorded.
Targets (review §6 item 3): rumination recall herd mean >= 0.85,
worst 5% >= 0.75.

Usage: python3 eval_rotated.py [--cache-dir eval_cache] [--quick]
  --quick: 5 test mounts, 3 augment copies (smoke test).
Outputs: prints the tables; writes eval_rotated_results.json.
Requires: numpy, pandas, scikit-learn, scipy (see README venv).
"""
import argparse
import json
import os
import sys
import time

import numpy as np
import pandas as pd
from sklearn.ensemble import RandomForestClassifier
from sklearn.tree import DecisionTreeClassifier

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rot_utils as ru

BASE = ru.BASE
sys.path.insert(0, ru.V41)
sys.path.insert(0, ru.V43)
import simulate as s1
import simulate_v43 as s43

COWS = ["cow1", "cow2", "cow3", "cow4", "cow5", "cow6"]
FEATS = ["mag_std", "tilt_deg", "chew_peaks_min", "steps_min",
         "rum_mag_frac", "hi3_mag_frac", "vedba", "odba",
         "gnorm_x", "gnorm_y", "gnorm_z"]
CLASSES = list(s43.CLASSES)
WIN = 125
FS = 12.5

CACHE = os.path.join(HERE, "eval_cache")


# ------------------------------------------------------------------ streams
def load_cow_12hz(cow):
    """Raw 25 Hz cow -> quantised, decimated 12.5 Hz stream + labels."""
    d = pd.read_csv(os.path.join(ru.V41, "data", "v2", f"{cow}.csv"))
    a = s1.quantise_dw12(d[["AccX", "AccY", "AccZ"]].values.astype(float))
    a = s43.decimate_12hz(a)
    lab = d["Label"].fillna("").astype(str).values[::2]
    return a, lab


def kept_indices(lab):
    """Window indices kept by the >=50%-labelled majority filter."""
    kept = []
    for k in range(0, len(lab) - WIN + 1, WIN):
        w = lab[k:k + WIN]
        m = w != ""
        if m.sum() < WIN // 2:
            continue
        kept.append(k // WIN)
    return kept


def stream_features(a_dec, lab, cow, canon, ref_kind, chew_derot,
                    cold_anchor=None):
    """Majority-window features for one 12.5 Hz stream.

    Reference = the cow's own central gravity, estimated WITHOUT
    labels. ref_kind 'mean' = stream mean (the 24 h running mean);
    'median' = component-wise stream median (robust: the mean is
    pulled toward eating windows, the median sits in the dominant
    head-up cluster); 'split' = MEAN for the de-rotation anchor
    (the mean is rotation-equivariant, the median is not) and
    MEDIAN for the tilt reference (the median is the better standing
    estimate: cow4 rumination tilt 2.5 deg vs the median, 9.2 deg
    vs the mean). R = minimal rotation taking the anchor onto the
    canonical target (canon['mean'] for 'mean'/'split',
    canon['ref'] for 'median'). gnorm_* come from the de-rotated
    window gravity; tilt_deg = angle(window gravity, tilt reference)
    — mount-invariant by construction (a rotation preserves angles),
    per-cow (absorbs neck angle + time budget).
    chew_derot: True = band-pass filters run on the de-rotated
    stream (chew on canonical Z); False = chew stays collar-frame Z.
    cold_anchor (fix round v4.4-fw-3, N3): if given (a 3-vector in
    g), the de-rotation anchor AND the tilt reference are forced to
    it instead of the stream mean/median — the cold-start
    simulation: on a brand-new collar the running mean/median have
    not converged yet and sit at the shipped default (G24_C, or
    the old (0,0,1000) for the before/after comparison).
    Returns a DataFrame with the 11 C features + cls + cow + window.
    """
    if cold_anchor is not None:
        anchor = np.asarray(cold_anchor, dtype=float)
        target = canon["mean"]
        tilt_ref = anchor
    elif ref_kind in ("mean", "split"):
        anchor = a_dec.mean(axis=0)
        target = canon["mean"]
        tilt_ref = (np.median(a_dec, axis=0) if ref_kind == "split"
                    else anchor)
    elif ref_kind == "median":
        anchor = np.median(a_dec, axis=0)
        target = canon["ref"]
        tilt_ref = anchor
    else:
        raise ValueError(ref_kind)
    R = ru.minimal_rotation(anchor, target)
    a_der = a_dec @ R.T
    a_feat = a_der if chew_derot else a_dec
    zbp, mbp = s43.prefilter_v43(a_feat, FS)
    rows = s43.majority_windows_v43(a_feat, zbp, mbp, lab, cow,
                                    "primary", WIN, 10, FS,
                                    s43.PRIMARY_MAP)
    df = pd.DataFrame(rows)
    if len(df) == 0:
        return df
    kept = kept_indices(lab)
    assert len(kept) == len(df), (cow, len(kept), len(df))
    nw = len(a_der) // WIN
    gm_der = a_der[:nw * WIN].reshape(nw, WIN, 3).mean(axis=1)[kept]
    gm_raw = a_dec[:nw * WIN].reshape(nw, WIN, 3).mean(axis=1)[kept]
    gn = gm_der / np.maximum(np.linalg.norm(gm_der, axis=1,
                                            keepdims=True), 1e-9)
    df["gx"] = gm_der[:, 0]
    df["gy"] = gm_der[:, 1]
    df["gz"] = gm_der[:, 2]
    df["gnorm_x"] = gn[:, 0]
    df["gnorm_y"] = gn[:, 1]
    df["gnorm_z"] = gn[:, 2]
    # Tilt vs the cow's OWN reference (== angle(de-rotated g, target)
    # when the tilt reference is the anchor; for 'split' the tilt
    # reference is the median while the anchor is the mean).
    df["tilt_deg"] = [ru.angle_deg(v, tilt_ref) for v in gm_raw]
    df["window"] = kept
    return df


def stream_features_old(a_dec, lab, cow):
    """Shipped firmware's features: no de-rotation; tilt vs the
    per-cow unsupervised median ref (median over all majority
    windows). Used for the baseline only."""
    zbp, mbp = s43.prefilter_v43(a_dec, FS)
    rows = s43.majority_windows_v43(a_dec, zbp, mbp, lab, cow,
                                    "primary", WIN, 10, FS,
                                    s43.PRIMARY_MAP)
    df = pd.DataFrame(rows)
    if len(df) == 0:
        return df
    ref = np.median(df[["gx", "gy", "gz"]].values, axis=0)
    df["tilt_deg"] = [ru.angle_deg(v, ref)
                      for v in df[["gx", "gy", "gz"]].values]
    df["window"] = kept_indices(lab)[:len(df)]
    return df


def cold_start_expand(df, a_dec, lab, cold_anchor, canon):
    """Cold-start (day-1) expansion of one test mount's feature frame.

    On a brand-new collar the running gravity mean starts at the
    shipped default (`cold_anchor`, g) and converges toward the
    stream mean with the C code's exact EMA (alpha 1/8192 per
    10 s window, tau ~22.7 h; features.c), and the stochastic
    median starts at the same default and slews toward the
    raw-sample median at most ~0.05 mg/window (features.c:
    GRAV_MEDIAN_SUBSAMPLE 10, step 1 Q8 unit). A FIXED cold anchor
    would be the wrong model — it can never de-rotate an unknown
    mount — so this function tiles the mount's windows cyclically
    to 24 h (8640 windows) and scores each copy with the anchor /
    median state at ITS time index: window j is de-rotated with
    the EMA state after j windows, then the state advances with
    that window's raw gravity. Only gnorm_* and tilt_deg change
    across copies (the band/chew features do not depend on the
    anchor in variant S); the other features repeat verbatim.
    The median slew is modelled at its MAXIMUM rate (a clip toward
    the stream median), i.e. optimistic: the real sign-based
    stochastic median converges no faster than this.
    Returns the expanded frame (8640 rows, same columns as df).
    """
    import math
    n_win = len(df)
    if n_win == 0:
        return df
    kept = kept_indices(lab)
    assert len(kept) == n_win, (len(kept), n_win)
    nw = len(a_dec) // WIN
    gm_raw = a_dec[:nw * WIN].reshape(nw, WIN, 3).mean(axis=1)[kept]
    gm_raw = gm_raw * 1000.0  # g -> mg
    stream_median = np.median(a_dec, axis=0) * 1000.0  # mg
    cold_mg = np.asarray(cold_anchor, dtype=float) * 1000.0
    target = np.asarray(canon["mean"], dtype=float) * 1000.0
    n_target = 8640  # 24 h of 10 s windows
    reps = int(math.ceil(n_target / n_win))
    big = pd.concat([df] * reps, ignore_index=True).iloc[:n_target].copy()
    big = big.reset_index(drop=True)
    anchor = cold_mg.copy()
    median = cold_mg.copy()
    gnorm = np.empty((n_target, 3))
    tilt = np.empty(n_target)
    for j in range(n_target):
        w = gm_raw[j % n_win]
        R = ru.minimal_rotation(anchor, target)
        g_der = R @ w
        nrm = max(np.linalg.norm(g_der), 1e-9)
        gnorm[j] = g_der / nrm
        tilt[j] = ru.angle_deg(w, median)
        # Advance the C state with THIS window's raw gravity.
        anchor = anchor + (w - anchor) / 8192.0
        step = np.clip(stream_median - median, -0.05, 0.05)
        median = median + step
    big["gnorm_x"] = gnorm[:, 0]
    big["gnorm_y"] = gnorm[:, 1]
    big["gnorm_z"] = gnorm[:, 2]
    big["tilt_deg"] = tilt
    return big


# ------------------------------------------------------------------ dataset
def build_streams(n_test, n_aug, variant, cache_dir, cold_anchor=None,
                  tag=""):
    """Return (orig, aug, test) feature frames + canon dict.

    variant: 'A'  = mean ref, chew de-rotated.
             'AB' = mean ref, chew collar-frame Z.
             'M'  = median ref, chew de-rotated.
             'MB' = median ref, chew collar-frame Z.
             'S'  = SPLIT: mean anchor for de-rotation, median for
                    tilt, chew collar-frame Z.
             'S2' = SPLIT, chew de-rotated.
             'old'= shipped features (baseline; aug unused).
    orig: {cow: df} as recorded (identity mount).
    aug:  {cow: [df x n_aug]} random mounts (training augmentation).
    test: {cow: [df x n_test]} random mounts (the virtual herd).
    Cached per (cow, kind, idx, variant) as pickle.
    cold_anchor (fix round v4.4-fw-3, N3): passed through to
    stream_features for the TEST frames only (training frames keep
    the converged stream mean/median — the shipped tree is trained
    on converged references; the cold anchor is a property of the
    collar at first boot, not of the training data). The cache tag
    keeps cold runs from colliding with warm pickles.
    tag: extra cache-filename tag (e.g. for different augmentation
    ranges) so a changed mount model never silently reuses stale
    pickles.
    """
    os.makedirs(cache_dir, exist_ok=True)
    raw = {}
    for cow in COWS:
        a, lab = load_cow_12hz(cow)
        raw[cow] = (a, lab)
    canon = {
        "mean": np.mean([a.mean(axis=0) for a, _ in raw.values()],
                        axis=0),
        "ref": np.mean([np.median(a, axis=0) for a, _ in raw.values()],
                       axis=0),
    }
    print(f"G24_CANON mean (g): {np.round(canon['mean'], 4)} "
          f"norm {np.linalg.norm(canon['mean']):.4f}")
    print(f"REF_CANON median (g): {np.round(canon['ref'], 4)} "
          f"norm {np.linalg.norm(canon['ref']):.4f}")

    def cached(cow, kind, idx, a_dec, lab):
        # The cache key includes the variant and the tag, so a
        # changed mount model never silently reuses a stale pickle.
        # (Cold-start expansion happens AFTER the cache load and is
        # never cached: it is a 24 h trajectory, not a frame.)
        suffix = f"{variant}{tag}"
        path = os.path.join(cache_dir, f"{cow}_{kind}{idx}_{suffix}.pkl")
        if os.path.exists(path):
            return pd.read_pickle(path)
        if variant == "old":
            df = stream_features_old(a_dec, lab, cow)
        elif variant == "A":
            df = stream_features(a_dec, lab, cow, canon, "mean", True)
        elif variant == "AB":
            df = stream_features(a_dec, lab, cow, canon, "mean", False)
        elif variant == "M":
            df = stream_features(a_dec, lab, cow, canon, "median", True)
        elif variant == "MB":
            df = stream_features(a_dec, lab, cow, canon, "median", False)
        elif variant == "S":
            df = stream_features(a_dec, lab, cow, canon, "split", False)
        elif variant == "S2":
            df = stream_features(a_dec, lab, cow, canon, "split", True)
        else:
            raise ValueError(variant)
        df.to_pickle(path)
        return df

    orig, aug, test = {}, {}, {}
    for cow in COWS:
        a, lab = raw[cow]
        orig[cow] = cached(cow, "orig", 0, a, lab)
    rng_aug = np.random.default_rng(ru.SEED_AUGMENT)
    for cow in COWS:
        a, lab = raw[cow]
        lst = []
        for i in range(n_aug):
            R, gain, bias = ru.sample_mount(rng_aug)
            a_m = ru.apply_mount(a, R, gain, bias)
            a_m = s1.quantise_dw12(a_m)
            lst.append(cached(cow, "aug", i, a_m, lab))
        aug[cow] = lst
    rng_test = np.random.default_rng(ru.SEED_MOUNTS)
    for cow in COWS:
        a, lab = raw[cow]
        lst = []
        for i in range(n_test):
            R, gain, bias = ru.sample_mount(rng_test)
            a_m = ru.apply_mount(a, R, gain, bias)
            a_m = s1.quantise_dw12(a_m)
            # Cold start applies to TEST frames only (see docstring):
            # the warm base frame is expanded to a 24 h EMA trajectory
            # from the shipped default (cold_start_expand).
            df_test = cached(cow, "test", i, a_m, lab)
            if cold_anchor is not None:
                df_test = cold_start_expand(df_test, a_m, lab,
                                            cold_anchor, canon)
            lst.append(df_test)
        test[cow] = lst
    return orig, aug, test, canon


# ------------------------------------------------------------------ scoring
def prf(y_true, y_pred):
    out = {}
    for c in CLASSES:
        tp = int(((y_pred == c) & (y_true == c)).sum())
        fp = int(((y_pred == c) & (y_true != c)).sum())
        fn = int(((y_pred != c) & (y_true == c)).sum())
        p = tp / (tp + fp) if tp + fp else 0.0
        r = tp / (tp + fn) if tp + fn else 0.0
        out[c] = dict(p=round(p, 3), r=round(r, 3),
                      f1=round(2 * p * r / (p + r), 3) if p + r else 0.0,
                      n=int((y_true == c).sum()))
    return out


def make_model(name, class_weight=None, max_depth=6,
               min_samples_leaf=20):
    cw = class_weight
    if name == "tree":
        return DecisionTreeClassifier(max_depth=max_depth,
                                      min_samples_leaf=min_samples_leaf,
                                      random_state=0, class_weight=cw)
    if name == "forest10":
        return RandomForestClassifier(n_estimators=10, max_depth=max_depth,
                                      min_samples_leaf=min_samples_leaf,
                                      random_state=0,
                                      n_jobs=-1, class_weight=cw)
    if name == "forest10f":
        return RandomForestClassifier(n_estimators=10, max_depth=max_depth,
                                      min_samples_leaf=min_samples_leaf,
                                      random_state=0,
                                      n_jobs=-1, max_features=None,
                                      class_weight=cw)
    if name == "forest300":
        return RandomForestClassifier(n_estimators=300, max_depth=max_depth,
                                      min_samples_leaf=min_samples_leaf,
                                      random_state=0,
                                      n_jobs=-1, class_weight=cw)
    raise ValueError(name)


def run_loco(frames_train, frames_test, model_name, class_weight=None,
             protocol="loco", rng=None, max_depth=6, min_samples_leaf=20):
    """LOCO over cows. frames_train[cow] = list of training dfs;
    frames_test[cow] = list of test dfs (one per virtual cow).
    protocol 'loco': score each mount's natural windows.
    protocol 'grok': resample 300 windows per mount per a Dirichlet
        time budget (eat .22 / rest .43 / rum .32 / walk .03,
        concentration 40), as in Grok's 1,000-cow test — balanced
        classes, so rumination recall is well estimated per cow.
    Returns pooled metrics + per-virtual-cow rumination recalls."""
    per_mount = []  # (cow, mount_idx, n_rum, rum_recall, acc)
    yt_all, yp_all = [], []
    budget_mean = {"eating": 0.22, "resting": 0.43,
                   "rumination": 0.32, "walking": 0.03}
    for tc in COWS:
        tr = pd.concat([df for c in COWS if c != tc
                        for df in frames_train[c]], ignore_index=True)
        tr = tr[tr.cls.isin(CLASSES)]
        m = make_model(model_name, class_weight, max_depth,
                       min_samples_leaf)
        m.fit(tr[FEATS].values, tr["cls"].values)
        for mi, df in enumerate(frames_test[tc]):
            te = df[df.cls.isin(CLASSES)]
            if len(te) == 0:
                continue
            if protocol == "grok":
                # Dirichlet budget, 300 windows, stratified by class.
                budget = rng.dirichlet(
                    [budget_mean[c] * 40 for c in CLASSES])
                parts = []
                for ci, c in enumerate(CLASSES):
                    sub = te[te.cls == c]
                    if len(sub) == 0:
                        continue
                    n = int(round(budget[ci] * 300))
                    parts.append(sub.sample(
                        n=n, replace=True,
                        random_state=int(rng.integers(0, 2**31))))
                te = pd.concat(parts, ignore_index=True)
            yp = m.predict(te[FEATS].values)
            yt = te["cls"].values
            yt_all.append(yt)
            yp_all.append(yp)
            n_rum = int((yt == "rumination").sum())
            r_rum = float(((yp == "rumination") & (yt == "rumination")).sum()
                          / n_rum) if n_rum else float("nan")
            per_mount.append(dict(cow=tc, mount=mi, n_rum=n_rum,
                                  rum_r=r_rum,
                                  acc=float((yt == yp).mean()),
                                  n=int(len(yt))))
    yt = np.concatenate(yt_all)
    yp = np.concatenate(yp_all)
    d = prf(yt, yp)
    macro = float(np.mean([d[c]["f1"] for c in CLASSES]))
    return dict(n=int(len(yt)), acc=round(float((yt == yp).mean()), 3),
                macro_f1=round(macro, 3), per_class=d,
                per_mount=per_mount)


def worst5(per_mount, min_rum=20):
    """Mean rumination recall of the worst 5% of virtual cows
    (mounts with >= min_rum true rumination windows). min_rum is
    in windows of the SCORED frame: cold-start tiled frames repeat
    each window ~19-39x, so a cold run must pass a scaled threshold
    (400) to apply the same exclusion as the warm protocol
    (cow1's 7 rumination windows stay excluded)."""
    sub = [p for p in per_mount if p["n_rum"] >= min_rum]
    sub = sorted(sub, key=lambda p: p["rum_r"])
    k = max(1, int(round(0.05 * len(per_mount))))
    worst = sub[:k]
    return dict(k=k, n_eligible=len(sub),
                worst5_rum_r=round(float(np.mean([p["rum_r"]
                                                  for p in worst])), 3),
                worst_mounts=[(p["cow"], p["mount"], round(p["rum_r"], 3),
                               p["n_rum"]) for p in worst])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cache-dir", default=CACHE)
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--variant", choices=["A", "AB", "M", "MB", "S", "S2"],
                    default="S")
    ap.add_argument("--protocol", choices=["loco", "grok"],
                    default="loco")
    ap.add_argument("--class-weight", choices=["none", "balanced"],
                    default="none")
    ap.add_argument("--models", default="tree,forest10,forest10f,forest300")
    ap.add_argument("--max-depth", type=int, default=6)
    ap.add_argument("--min-leaf", type=int, default=20)
    ap.add_argument("--n-aug", type=int, default=None,
                    help="augmented copies per training cow (default: "
                    "ru.N_AUGMENT = 8)")
    ap.add_argument("--aug-scale", type=float, default=1.0,
                    help="scale factor for the mount-model spreads "
                    "(roll/pitch/yaw SD, gain/bias SD) in BOTH the "
                    "training augmentation and the test mounts")
    ap.add_argument("--tag", default="",
                    help="extra cache-filename tag (required when "
                    "--aug-scale or --n-aug change the streams)")
    ap.add_argument("--worst-min-rum", type=int, default=20,
                    help="worst-5%% eligibility: mounts with fewer "
                    "rumination windows are excluded (use 400 for "
                    "cold-start tiled frames)")
    ap.add_argument("--cold-anchor", choices=["none", "g24c", "z1000"],
                    default="none",
                    help="cold-start day-1 test: tile each test mount "
                    "to 24 h and run the C EMA from the shipped "
                    "default (g24c = G24_C, z1000 = old (0,0,1000)) "
                    "instead of the converged stream mean/median")
    ap.add_argument("--no-baseline", action="store_true")
    args = ap.parse_args()
    n_test = 5 if args.quick else ru.N_TEST_MOUNTS
    n_aug = 3 if args.quick else (args.n_aug or ru.N_AUGMENT)
    cw = None if args.class_weight == "none" else "balanced"
    rng = np.random.default_rng(20261203)
    t0 = time.time()
    if args.aug_scale != 1.0:
        ru.ROLL_SD_DEG *= args.aug_scale
        ru.PITCH_SD_DEG *= args.aug_scale
        ru.YAW_SD_DEG *= args.aug_scale
        ru.GAIN_LOG_SD *= args.aug_scale
        ru.BIAS_SD_MG *= args.aug_scale
    cold = None
    if args.cold_anchor == "g24c":
        cold = np.array([-0.068, 0.709, 0.449])
    elif args.cold_anchor == "z1000":
        cold = np.array([0.0, 0.0, 1.0])

    orig, aug, test, canon = build_streams(n_test, n_aug, args.variant,
                                           args.cache_dir, cold,
                                           args.tag)
    print(f"[{time.time() - t0:.0f}s] streams built "
          f"(variant {args.variant}, protocol {args.protocol}, "
          f"class_weight {args.class_weight})")
    for cow in COWS:
        print(f"  {cow}: orig {len(orig[cow])} windows, "
              f"aug {len(aug[cow][0])} each, "
              f"test {len(test[cow][0])} each")

    # Training frames: original + augmented, per cow.
    train_frames = {c: [orig[c]] + aug[c] for c in COWS}
    results = {}
    if not args.no_baseline:
        # Baseline: old features, no augmentation, no de-rotation.
        orig_old, _, test_old, _ = build_streams(n_test, 0, "old",
                                                 args.cache_dir)
        print("\n=== BASELINE: shipped tree, old features, rotated herd ===")
        r = run_loco({c: [orig_old[c]] for c in COWS}, test_old, "tree",
                     None, args.protocol, rng, args.max_depth,
                     args.min_leaf)
        w = worst5(r["per_mount"], min_rum=args.worst_min_rum)
        print(f"  acc={r['acc']} macroF1={r['macro_f1']} "
              f"rum_R={r['per_class']['rumination']['r']} "
              f"worst5_rum_R={w['worst5_rum_r']} (k={w['k']}, "
              f"eligible={w['n_eligible']})")
        results["baseline_rotated"] = {k: r[k] for k in
                                       ("n", "acc", "macro_f1", "per_class")}
        results["baseline_rotated"]["worst5"] = w

    for name in args.models.split(","):
        print(f"\n=== {name}: ROTATED herd (train orig+aug, "
              f"test {n_test} mounts/cow) ===")
        r = run_loco(train_frames, test, name, cw, args.protocol, rng,
                     args.max_depth, args.min_leaf)
        w = worst5(r["per_mount"], min_rum=args.worst_min_rum)
        print(f"  n={r['n']} acc={r['acc']} macroF1={r['macro_f1']}")
        for c in CLASSES:
            pc = r["per_class"][c]
            print(f"    {c:11s} n={pc['n']:4d} "
                  f"P={pc['p']:.3f} R={pc['r']:.3f} F1={pc['f1']:.3f}")
        print(f"  rumination recall herd mean={r['per_class']['rumination']['r']} "
              f"worst5={w['worst5_rum_r']} (k={w['k']}, "
              f"eligible={w['n_eligible']})")
        print(f"  worst mounts: {w['worst_mounts']}")
        key = f"{name}_rotated_{args.protocol}"
        results[key] = {k: r[k] for k in
                        ("n", "acc", "macro_f1", "per_class")}
        results[key]["worst5"] = w
        results[key]["per_mount"] = [
            {k: (round(v, 3) if isinstance(v, float) else v)
             for k, v in p.items()} for p in r["per_mount"]]

        print(f"=== {name}: UNROTATED LOCO (same training) ===")
        r2 = run_loco(train_frames, {c: [orig[c]] for c in COWS}, name,
                      cw, "loco", rng, args.max_depth, args.min_leaf)
        print(f"  n={r2['n']} acc={r2['acc']} macroF1={r2['macro_f1']} "
              f"rum_R={r2['per_class']['rumination']['r']}")
        for c in CLASSES:
            pc = r2["per_class"][c]
            print(f"    {c:11s} P={pc['p']:.3f} R={pc['r']:.3f} "
                  f"F1={pc['f1']:.3f}")
        results[f"{name}_unrotated"] = {k: r2[k] for k in
                                        ("n", "acc", "macro_f1",
                                         "per_class")}
    results["canon_mean_g"] = [round(float(v), 4) for v in canon["mean"]]
    results["canon_ref_g"] = [round(float(v), 4) for v in canon["ref"]]
    results["variant"] = args.variant
    results["protocol"] = args.protocol
    results["class_weight"] = args.class_weight
    results["max_depth"] = args.max_depth
    results["min_leaf"] = args.min_leaf
    results["n_augment"] = n_aug
    results["aug_scale"] = args.aug_scale
    results["cold_anchor"] = args.cold_anchor
    results["n_test_mounts"] = n_test
    results["n_augment"] = n_aug
    tag = f"_{args.tag}" if args.tag else ""
    cold = f"_cold-{args.cold_anchor}" if args.cold_anchor != "none" else ""
    out = os.path.join(
        HERE,
        f"eval_rotated_results_{args.variant}_{args.protocol}_"
        f"{args.class_weight}{tag}{cold}.json")
    with open(out, "w") as fh:
        json.dump(results, fh, indent=2)
    print(f"\n[wrote] {out}  ({time.time() - t0:.0f}s total)")


if __name__ == "__main__":
    main()
