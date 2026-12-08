"""v4.4 smart cow collar — simulator: classifier (incl. Grok's 10-tree
forest), wake/sleep state machine (SLEEP_DUR=1, 40.96 s), and the
gated-classification counterfactual.

BASELINE: the v4.3 pipeline is reproduced first by reproduce_v43.py
(28/28 checks passed — same code, same data, same numbers). This script
reuses that pipeline (imported from ../v4.3-sim/simulate_v43.py) and
adds only the v4.4-specific models:

  - 10-tree depth-6 forest (Grok's claimed model: 86% overall / 87%
    rumination recall at 12.5 Hz) alongside the 300-tree ceiling and the
    shippable depth-6 tree, same LOCO discipline, same features.
  - DW12 activity/inactivity state machine at 12.5 Hz: WAKE_UP_THS
    62.5 mg per-axis, WAKE_DUR 1 sample, SLEEP_DUR = 1 -> 512/ODR =
    40.96 s of below-threshold dynamic accel to enter sleep; any
    above-threshold sample wakes. Reports wakes/hour, awake duty, and
    the per-window asleep fraction.
  - GATED counterfactual: the v4.4 design NEVER gates classification
    on the sleep state — this run only checks whether Grok's warning
    (gating cuts rumination recall 87% -> 29%) is real. Gated
    prediction = "resting" for any 10 s window that is >50% asleep,
    model prediction otherwise. Reported for the tree, the 10-tree
    forest and the 300-tree forest.

Method notes (same as v4.3-sim):
  - Datasets: Japanese Black Beef Cow v2.0.0 (6 adult cows, 25 Hz) +
    ActBeCalf (30 calves), from ../v4.1-sim/data/, not re-downloaded.
  - 12.5 Hz emulation: causal 2nd-order Butterworth low-pass at
    3.125 Hz, then decimate by 2. 10 s non-overlapping majority
    windows, >=50% labelled. 4 classes. Unsupervised standing
    reference from ALL majority windows (same as v4.1-sim v2).
  - Held-out: LOCO over the 6 adult cows (models fit on TRAIN cows
    only); calves fixed 20/10 split. Pooled P/R/F1 + per-fold ranges.
  - Dynamic accel for the state machine: sample minus trailing 1 s
    mean (causal HP approximation of the DW12 activity path,
    datasheet section 3.2.4), per-axis max (the datasheet rule: "when
    at least one of the axes exceeds the threshold").
  - The 0.5 s power-up blank and reed 20/20 recovery are
    firmware/bench items — NOT tested here. Heat/estrus: NO labels —
    UNTESTED. Adult lying as a separate class: 30.6 s total — folded
    into "resting", NOT reported separately. Calf rumination: not
    validated (same as v4.3).

Usage: python3 simulate_v44.py [--odr 12.5|25] [--out outputs]
Outputs:
  outputs/metrics_v44_{odr}hz_10s.json
  outputs/features_v44_{odr}hz_10s.csv (with asleep_frac at 12.5 Hz)
  outputs/wake_state_v44_12.5hz.json
"""
import argparse, glob, json, math, os, sys
import numpy as np
import pandas as pd
from sklearn.ensemble import RandomForestClassifier
from sklearn.tree import DecisionTreeClassifier

V44 = os.path.dirname(os.path.abspath(__file__))
V43 = os.path.abspath(os.path.join(V44, "..", "v4.3-sim"))
V41 = os.path.abspath(os.path.join(V44, "..", "v4.1-sim"))
sys.path.insert(0, V41)
sys.path.insert(0, V43)
import simulate as s1
import simulate_v2 as s2
import simulate_v43 as s43

CLASSES = s43.CLASSES
FEATURES = s43.FEATURES
THR_G = 0.0625          # 62.5 mg, WK_THS=2
SLEEP_SAMPLES = 512     # SLEEP_DUR=1 -> 512/ODR = 40.96 s at 12.5 Hz


# ---------------------------------------------------------------- sleep state
def sleep_state_machine(dyn_max, thr=THR_G, sleep_samples=SLEEP_SAMPLES):
    """DW12 activity/inactivity state machine on the per-axis-max
    dynamic series. Returns (asleep bool array, n_wakes, wake_idx).
    Starts awake. Enters sleep after `sleep_samples` consecutive
    below-threshold samples; any above-threshold sample wakes."""
    below = dyn_max < thr
    n = len(below)
    asleep = np.zeros(n, dtype=bool)
    # run-length of consecutive below-threshold samples ending at each idx
    # (vectorised via cumulative counts reset at above-threshold samples)
    run = np.zeros(n, dtype=np.int64)
    c = 0
    for i in range(n):
        c = c + 1 if below[i] else 0
        run[i] = c
    # sleep is entered at the first sample where run >= sleep_samples,
    # and lasts until the next above-threshold sample.
    state_asleep = False
    wake_idx = []
    for i in range(n):
        if not state_asleep:
            if run[i] >= sleep_samples:
                state_asleep = True
        else:
            if not below[i]:
                state_asleep = False
                wake_idx.append(i)
        asleep[i] = state_asleep
    return asleep, len(wake_idx), wake_idx


def build_sleep_series(odr=12.5):
    """Per-cow (dynamic-max series, label array, asleep array) at the
    given ODR. Same dynamic series as s43.wake_run."""
    fs = float(odr)
    step = 2 if odr == 12.5 else 1
    win_s = int(fs)
    out = []
    for f in sorted(glob.glob(os.path.join(s43.DATA, "v2", "cow*.csv"))):
        cow = os.path.basename(f)[:-4]
        d = pd.read_csv(f)
        a = s1.quantise_dw12(d[["AccX", "AccY", "AccZ"]].values.astype(float))
        if step == 2:
            a = s43.decimate_12hz(a)
        lab = d["Label"].fillna("").astype(str).values[::step]
        csum = np.vstack([np.zeros((1, 3)), np.cumsum(a, axis=0)])
        n = len(a)
        idx = np.arange(n)
        lo = np.maximum(0, idx - win_s + 1)
        trail = (csum[idx + 1] - csum[lo]) / (idx - lo + 1)[:, None]
        dyn = a - trail
        dyn_max = np.abs(dyn).max(axis=1)
        asleep, n_wakes, _ = sleep_state_machine(dyn_max)
        out.append(dict(cow=cow, dyn_max=dyn_max, lab=lab, asleep=asleep,
                        n_wakes=n_wakes, seconds=n / fs))
    return out, fs


def window_asleep_fractions(series, win_sec, odr):
    """Map the asleep arrays onto the classifier's majority-window grid.
    Returns dict cow -> (win_start list, asleep_frac list) for windows
    that pass the >=50% labelled filter (same filter as
    s43.majority_windows_v43)."""
    fs = float(odr)
    win = int(win_sec * fs)
    out = {}
    for s in series:
        lab = s["lab"]
        starts, fracs = [], []
        for k in range(0, len(lab) - win + 1, win):
            w = lab[k:k + win]
            m = w != ""
            if m.sum() < win // 2:
                continue
            starts.append(k)
            fracs.append(float(s["asleep"][k:k + win].mean()))
        out[s["cow"]] = (starts, fracs)
    return out


# ---------------------------------------------------------------- classifier
def run_loco_v44(df, win_sec, odr, out_dir, asleep_by_cow=None):
    """LOCO over adult cows + fixed calf split. Fits forest300, tree6
    and forest10 (Grok's model) per fold. If asleep_by_cow is given
    (12.5 Hz), also scores the GATED counterfactual (window >50%
    asleep -> 'resting')."""
    prim = df[df.dataset == "primary"].copy()
    calf = df[df.dataset == "calf"].copy()
    refs_p = s2.unsupervised_refs(prim)
    refs_c = s2.unsupervised_refs(calf)
    prim = s1.add_tilt(prim, refs_p)
    calf = s1.add_tilt(calf, refs_c)
    # attach asleep fractions BEFORE the 4-class filter: the replayed
    # window grid covers ALL majority windows (including unmapped-label
    # ones), in the same order as the unfiltered frame. Attaching after
    # filtering would misalign the fractions.
    if asleep_by_cow is not None:
        fracs = []
        for cow in prim.cow.values:
            starts, fr = asleep_by_cow[cow]
            fracs.append(fr.pop(0))
        prim = prim.assign(asleep_frac=fracs)
    df_all = pd.concat([prim, calf], ignore_index=True)
    prim = prim[prim.cls.isin(CLASSES)].copy()
    calf = calf[calf.cls.isin(CLASSES)].copy()
    X_cols = FEATURES

    cows = sorted(prim.cow.unique())
    models = {
        "forest300": lambda: RandomForestClassifier(
            n_estimators=300, random_state=0, n_jobs=-1),
        "tree6": lambda: DecisionTreeClassifier(
            max_depth=6, min_samples_leaf=20, random_state=0),
        "forest10": lambda: RandomForestClassifier(
            n_estimators=10, max_depth=6, min_samples_leaf=20,
            random_state=0, n_jobs=-1),
    }
    fold_preds = {m: [] for m in models}
    fold_preds_gated = {m: [] for m in models}
    fold_true, fold_f1, fold_f1_gated = [], {}, {}
    for tc in cows:
        train = prim[prim.cow != tc]
        test = prim[prim.cow == tc]
        Xtr = train[X_cols].values
        ytr = train["cls"].values
        Xte = test[X_cols].values
        yte = test["cls"].values
        for name, mk in models.items():
            mdl = mk()
            mdl.fit(Xtr, ytr)
            pr = mdl.predict(Xte)
            fold_preds[name].append(pr)
            d = s43.per_class_prf(yte, pr)
            fold_f1.setdefault(name, {})[tc] = {c: d[c]["f1"] for c in CLASSES}
            if asleep_by_cow is not None:
                gated = np.where(test["asleep_frac"].values > 0.5,
                                 "resting", pr)
                fold_preds_gated[name].append(gated)
                dg = s43.per_class_prf(yte, gated)
                fold_f1_gated.setdefault(name, {})[tc] = {
                    c: dg[c]["f1"] for c in CLASSES}
        fold_true.append(yte)
        print(f"[fold {tc}] n_test={len(test)}", flush=True)

    def pool(preds):
        y_true = np.concatenate(fold_true)
        y_pred = np.concatenate(preds)
        d = s43.per_class_prf(y_true, y_pred)
        acc = float((y_true == y_pred).mean())
        macro = float(np.mean([d[c]["f1"] for c in CLASSES]))
        return dict(n=int(len(y_true)), accuracy=round(acc, 3),
                    macro_f1=round(macro, 3),
                    always_resting_accuracy=round(
                        float((y_true == "resting").mean()), 3),
                    per_class=d, confusion=s43.confusion(y_true, y_pred))

    res = dict(version="v4.4", win_sec=win_sec, odr_hz=odr,
               method=("10 s majority windows, >=50% labelled, 4-class, "
                       "LOCO adults / fixed 20/10 calves, unsupervised "
                       "standing reference, DW12-emulated signal, "
                       "12.5 Hz = 3.125 Hz low-pass + decimate by 2. "
                       "forest10 = RandomForest 10 trees, max_depth 6, "
                       "min_samples_leaf 20 (Grok's claimed model)."),
               counts=dict(primary_majority_scored=int(len(prim)),
                           calf_majority_scored=int(len(calf))),
               class_counts_primary={c: int((prim.cls == c).sum())
                                     for c in CLASSES})
    for name in models:
        res[f"adults_{name}"] = pool(fold_preds[name])
        res[f"adults_{name}"]["per_fold_f1"] = fold_f1[name]
        if asleep_by_cow is not None:
            res[f"adults_{name}_gated"] = pool(fold_preds_gated[name])
            res[f"adults_{name}_gated"]["per_fold_f1"] = fold_f1_gated[name]

    # calves: fixed 20/10 split, all three models
    def calf_num(c):
        return int("".join(ch for ch in str(c) if ch.isdigit()) or 0)
    calf_ids = sorted(calf.cow.unique(), key=calf_num)
    train_ids, test_ids = calf_ids[:20], calf_ids[20:]
    train = calf[calf.cow.isin(train_ids)]
    test = calf[calf.cow.isin(test_ids)]
    yte = test["cls"].values
    for name, mk in models.items():
        mdl = mk()
        mdl.fit(train[X_cols].values, train["cls"].values)
        pr = mdl.predict(test[X_cols].values)
        d = s43.per_class_prf(yte, pr)
        res[f"calves_{name}"] = dict(
            n=int(len(yte)), accuracy=round(float((yte == pr).mean()), 3),
            macro_f1=round(float(np.mean([d[c]["f1"] for c in CLASSES])), 3),
            per_class=d, confusion=s43.confusion(yte, pr))
    path = os.path.join(out_dir, f"metrics_v44_{odr}hz_{win_sec}s.json")
    with open(path, "w") as fh:
        json.dump(res, fh, indent=2)
    print(f"[wrote] {path}", flush=True)
    for k in sorted(res):
        if k.startswith("adults_"):
            d = res[k]
            print(f"  {k}: n={d['n']} acc={d['accuracy']} "
                  f"macroF1={d['macro_f1']}", flush=True)
            for c in CLASSES:
                pc = d["per_class"][c]
                print(f"    {c}: pos={pc['n_positive']} "
                      f"P={pc['precision']} R={pc['recall']} "
                      f"F1={pc['f1']}", flush=True)
    return res, df_all


# ---------------------------------------------------------------- wake state
def wake_state_report(odr=12.5):
    """SLEEP_DUR=1 state machine at 12.5 Hz: wakes/hour, awake duty,
    asleep fraction by majority label, rumination-bout analysis."""
    series, fs = build_sleep_series(odr)
    total_s = sum(s["seconds"] for s in series)
    total_wakes = sum(s["n_wakes"] for s in series)
    asleep_all = np.concatenate([s["asleep"] for s in series])
    lab_all = np.concatenate([s["lab"] for s in series])
    win = int(10 * fs)
    # per-window asleep fraction by majority label
    by_label = {}
    rum_windows_asleep = 0
    rum_windows_total = 0
    for s in series:
        lab, asleep = s["lab"], s["asleep"]
        for k in range(0, len(lab) - win + 1, win):
            w = lab[k:k + win]
            m = w != ""
            if m.sum() < win // 2:
                continue
            vals, cnts = np.unique(w[m], return_counts=True)
            lb = vals[np.argmax(cnts)]
            frac = float(asleep[k:k + win].mean())
            key = lb if lb in ("RES", "RUS", "FES", "GRZ", "MOV", "REL") \
                else "other"
            n, fsum, na = by_label.get(key, (0, 0.0, 0))
            by_label[key] = (n + 1, fsum + frac, na + int(frac > 0.5))
            if lb == "RUS":
                rum_windows_total += 1
                rum_windows_asleep += int(frac > 0.5)
    # rumination bouts: contiguous RUS runs >= 20 s
    bout_fracs = []
    for s in series:
        for s0, e0, lb in s1.chunk_runs(s["lab"]):
            if lb != "RUS" or (e0 - s0) / fs < 20:
                continue
            bout_fracs.append(float(s["asleep"][s0:e0].mean()))
    bout_fracs = np.array(bout_fracs)
    out = dict(
        version="v4.4-wake-state", odr_hz=odr,
        sleep_dur_samples=SLEEP_SAMPLES,
        sleep_dur_s=round(SLEEP_SAMPLES / fs, 2),
        threshold_mg=62.5,
        method=("DW12 activity/inactivity state machine on the "
                "per-axis-max dynamic series (trailing 1 s mean HP). "
                "Sleep entered after 512 consecutive below-threshold "
                "samples (40.96 s at 12.5 Hz); any above-threshold "
                "sample wakes. Starts awake."),
        total_hours=round(total_s / 3600.0, 2),
        total_wake_events=total_wakes,
        wakes_per_hour=round(total_wakes / (total_s / 3600.0), 2),
        awake_duty=round(float(1.0 - asleep_all.mean()), 3),
        asleep_fraction_overall=round(float(asleep_all.mean()), 3),
        asleep_fraction_by_majority_label={
            k: dict(windows=n, mean_asleep_frac=round(fsum / n, 3),
                    windows_majority_asleep=na,
                    share_majority_asleep=round(na / n, 3))
            for k, (n, fsum, na) in sorted(by_label.items())},
        rumination_windows=dict(total=rum_windows_total,
                                majority_asleep=rum_windows_asleep,
                                share_majority_asleep=round(
                                    rum_windows_asleep /
                                    rum_windows_total, 3)
                                if rum_windows_total else None),
        rumination_bouts_ge_20s=dict(
            n=int(len(bout_fracs)),
            mean_asleep_frac=round(float(bout_fracs.mean()), 3)
            if len(bout_fracs) else None,
            median_asleep_frac=round(float(np.median(bout_fracs)), 3)
            if len(bout_fracs) else None,
            bouts_majority_asleep=int((bout_fracs > 0.5).sum())
            if len(bout_fracs) else None,
            share_majority_asleep=round(
                float((bout_fracs > 0.5).mean()), 3)
            if len(bout_fracs) else None,
            bouts_fully_asleep=int((bout_fracs > 0.9).sum())
            if len(bout_fracs) else None),
        note=("The '10 min still' bench bar (0 false wakes in 10 min "
              "stationary on a motionless pod) is NOT testable on cow "
              "data — a live cow is never motionless for 10 min. "
              "The wakes/hour and awake-duty numbers above are the "
              "field-relevant ones."))
    return out, series


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--odr", type=float, choices=[12.5, 25.0], default=None)
    ap.add_argument("--out", default=os.path.join(V44, "outputs"))
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    odrs = (args.odr,) if args.odr else (12.5, 25.0)
    for odr in odrs:
        print(f"\n===== classifier ODR {odr} Hz, window 10 s =====", flush=True)
        df, fs_info = s43.load_all(10, odr)
        asleep_by_cow = None
        if odr == 12.5:
            # sleep-state fractions for the gated counterfactual
            series, fs = build_sleep_series(12.5)
            asleep_by_cow = window_asleep_fractions(series, 10, 12.5)
            # sanity: row counts per cow must match the replayed grid
            for cow, (starts, fr) in asleep_by_cow.items():
                n_df = int((df[(df.dataset == "primary") &
                               (df.cow == cow)]).shape[0])
                assert len(fr) == n_df, \
                    f"window-grid mismatch {cow}: {len(fr)} vs {n_df}"
            print("[gating] window-grid replay matches the feature "
                  "frame per cow", flush=True)
        res, df_all = run_loco_v44(df, 10, odr, args.out, asleep_by_cow)
        df_all.to_csv(os.path.join(
            args.out, f"features_v44_{odr}hz_10s.csv"), index=False)
        if odr == 12.5:
            print("\n===== wake state machine (SLEEP_DUR=1, 40.96 s) =====",
                  flush=True)
            wrep, _ = wake_state_report(12.5)
            path = os.path.join(args.out, "wake_state_v44_12.5hz.json")
            with open(path, "w") as fh:
                json.dump(wrep, fh, indent=2)
            print(f"[wrote] {path}", flush=True)
            print(f"  wakes/hour={wrep['wakes_per_hour']} "
                  f"awake_duty={wrep['awake_duty']} "
                  f"rumination windows majority-asleep="
                  f"{wrep['rumination_windows']['share_majority_asleep']} "
                  f"bouts majority-asleep="
                  f"{wrep['rumination_bouts_ge_20s']['share_majority_asleep']}",
                  flush=True)


if __name__ == "__main__":
    main()
