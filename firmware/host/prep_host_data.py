#!/usr/bin/env python3
"""Prepare host-test inputs from the v4.4 sim data.

For each adult cow in the primary dataset:
  - load the 25 Hz raw data (v4.1-sim/data/v2/cow*.csv), quantise to the
    DW12 grid and decimate to 12.5 Hz exactly as the sim does
    (simulate.quantise_dw12 + simulate_v43.decimate_12hz), then
    re-quantise the decimated stream to int16 DW12 counts, LEFT-
    JUSTIFIED (x16) — this is what the real chip outputs at 12.5 Hz
    ODR (review B1) — and write host/data/<cow>.bin — the FULL
    stream (all complete 10 s windows), header: n_windows, 125, 3.
  - write the per-cow standing reference (unsupervised median gravity,
    mg) to host/data/<cow>.ref (3 ints).
  - write host/data/<cow>.kept.txt: the stream window indices that the
    sim's majority-window filter kept (>= 50% of the window labelled),
    in order. The sim's feature CSV rows for that cow line up with these
    indices one-to-one (asserted here, including the majority label).
  - copy the expected per-window features (sim, float) to
    host/data/<cow>.expected.csv (same order as .kept.txt).

The C test streams the FULL .bin (filter state evolves through
unlabelled windows too, as on the collar) and compares features only
on the kept windows.
"""
import os, sys, struct
import numpy as np
import pandas as pd

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.dirname(HERE)
BASE = os.path.abspath(os.path.join(FW, ".."))
V44 = os.path.join(BASE, "v4.4-sim")
V41 = os.path.join(BASE, "v4.1-sim")
V43 = os.path.join(BASE, "v4.3-sim")
sys.path.insert(0, V41)
sys.path.insert(0, V43)
import simulate as s1
import simulate_v2 as s2
import simulate_v43 as s43

OUT = os.path.join(HERE, "data")
os.makedirs(OUT, exist_ok=True)
LSB = 4.0 / 4096.0  # 0.977 mg
WIN = 125

def main():
    df = pd.read_csv(os.path.join(V44, "outputs", "features_v44_12.5hz_10s.csv"))
    prim = df[df.dataset == "primary"].copy()
    refs = s2.unsupervised_refs(prim)
    prim = s1.add_tilt(prim, refs)
    cows = sorted(prim.cow.unique())
    print("cows:", cows)
    for cow in cows:
        raw = pd.read_csv(os.path.join(V41, "data", "v2", f"{cow}.csv"))
        acc = raw[["AccX", "AccY", "AccZ"]].values.astype(float)
        a = s1.quantise_dw12(acc)
        d = s43.decimate_12hz(a)              # float g at 12.5 Hz
        lab = raw["Label"].fillna("").astype(str).values[::2]
        # DW12 counts, LEFT-JUSTIFIED (x16) — exactly what the chip
        # outputs at 12.5 Hz ODR (LP1, 12-bit in a 16-bit register;
        # review B1). dw12_read_fifo() shifts >> 4 on the collar; the
        # host tests shift explicitly to mirror it. Range check: the
        # 12-bit value is clipped to [-2048, 2047] BEFORE the shift
        # into the left-justified slot, so the int16 never overflows
        # (-2048*16 = -32768, 2047*16 = 32752).
        q12 = np.clip(np.round(d / LSB), -2048, 2047).astype(np.int32)
        q = (q12 * 16).astype(np.int16)
        nw = len(q) // WIN
        q = q[:nw * WIN]
        with open(os.path.join(OUT, f"{cow}.bin"), "wb") as f:
            f.write(struct.pack("<iii", nw, WIN, 3))
            f.write(q.astype("<i2").tobytes())
        ref = refs[cow]                       # g units
        ref_mg = [int(round(v * 1000)) for v in ref]
        with open(os.path.join(OUT, f"{cow}.ref"), "w") as f:
            f.write("%d %d %d\n" % tuple(ref_mg))
        # Majority-window filter, exactly as s43.majority_windows_v43.
        kept = []
        for k in range(0, len(d) - WIN + 1, WIN):
            w = lab[k:k + WIN]
            m = w != ""
            if m.sum() < WIN // 2:
                continue
            kept.append(k // WIN)
        exp = prim[prim.cow == cow].copy().reset_index(drop=True)
        assert len(exp) == len(kept), \
            f"{cow}: expected {len(exp)} rows, kept {len(kept)} windows"
        # Verify the majority label lines up with the CSV row order.
        for j, wi in enumerate(kept):
            w = lab[wi * WIN:(wi + 1) * WIN]
            m = w != ""
            vals, cnts = np.unique(w[m], return_counts=True)
            assert vals[np.argmax(cnts)] == exp.loc[j, "label"], \
                f"{cow} window {wi}: label mismatch"
        with open(os.path.join(OUT, f"{cow}.kept.txt"), "w") as f:
            f.write("\n".join(str(i) for i in kept) + "\n")
        exp.to_csv(os.path.join(OUT, f"{cow}.expected.csv"), index=False)
        print(f"  {cow}: stream {nw} windows, kept {len(kept)}, ref_mg={ref_mg}")

if __name__ == "__main__":
    main()
