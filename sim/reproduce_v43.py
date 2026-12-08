"""v4.4-sim step 0 — BASELINE REPRODUCTION.

Re-runs the v4.3 pipeline (same code, imported from ../v4.3-sim) and
compares the headline numbers against the stored v4.3 outputs. If any
headline number fails to reproduce, STOP — do not trust new numbers.
"""
import json, os, sys
import numpy as np

V44 = os.path.dirname(os.path.abspath(__file__))
V43 = os.path.abspath(os.path.join(V44, "..", "v4.3-sim"))
V41 = os.path.abspath(os.path.join(V44, "..", "v4.1-sim"))
sys.path.insert(0, V41)
sys.path.insert(0, V43)
import simulate_v43 as s43
import adc_brownout as ab

OUT = os.path.join(V44, "outputs", "baseline")
os.makedirs(OUT, exist_ok=True)
V43OUT = os.path.join(V43, "outputs")

def close(a, b, tol=0.002):
    return abs(a - b) <= tol

checks = []
def check(name, got, want, tol=0.002):
    ok = close(got, want, tol)
    checks.append((name, got, want, ok))
    print(f"[{'PASS' if ok else 'FAIL'}] {name}: got {got}, want {want}", flush=True)

# --- analytic: ADC + brown-out spot values ---
adc = ab.adc_model(4.0, 5.0, with_c7=True)
tot = adc["settle_residual_mv"] + adc["kickback_residual_mv"]
check("ADC total error with C7 (mV)", round(tot, 2), 0.94, tol=0.05)
vmin57, _ = ab.pulse_min_v(3.3, 300, cdec_uf=57.0)
check("brown-out 3.3V/300ohm/57uF Vmin (V)", vmin57, 2.961)
vmin57_30, _ = ab.pulse_min_v(3.0, 300, cdec_uf=57.0)
check("brown-out 3.0V/300ohm/57uF Vmin (V)", vmin57_30, 2.660)

# --- classifier + wake at 12.5 Hz, 10 s ---
print("loading features 12.5 Hz 10 s ...", flush=True)
df, fs_info = s43.load_all(10, 12.5)
print(f"[windows] {len(df)} majority windows", flush=True)
res, df_all = s43.run_loco(df, 10, 12.5, OUT)
df_all.to_csv(os.path.join(OUT, "features_v44_baseline_12.5hz_10s.csv"), index=False)
wake = s43.wake_run(12.5, OUT)

stored = json.load(open(os.path.join(V43OUT, "metrics_v43_12.5hz_10s.json")))
for model, key in (("forest300", "adults_forest"), ("tree6", "adults_tree")):
    for field in ("accuracy", "macro_f1"):
        check(f"classifier {model} {field}", res[key][field], stored[key][field])
    for c in ("walking", "eating", "rumination", "resting"):
        check(f"classifier {model} {c} F1", res[key]["per_class"][c]["f1"],
              stored[key]["per_class"][c]["f1"])
        check(f"classifier {model} {c} recall", res[key]["per_class"][c]["recall"],
              stored[key]["per_class"][c]["recall"])

stored_wake = json.load(open(os.path.join(V43OUT, "wake_v43_12.5hz.json")))
pa = wake["per_axis_DUR1_primary"]
spa = stored_wake["per_axis_DUR1_primary"]
check("wake MOV bouts detected", pa["mov_bouts_with_wake"], spa["mov_bouts_with_wake"], tol=0)
check("wake MOV bouts total", pa["mov_bouts"], spa["mov_bouts"], tol=0)
check("wake false-wake window rate", pa["false_wake_window_rate"], spa["false_wake_window_rate"])
check("wake false wakes / stationary hour", pa["false_wake_rate_per_stationary_hour"],
      spa["false_wake_rate_per_stationary_hour"], tol=0.5)
check("wake MOV latency p90", pa["mov_latency_s"]["p90"], spa["mov_latency_s"]["p90"], tol=0.05)

n_fail = sum(1 for _, _, _, ok in checks if not ok)
print(f"\n=== REPRODUCTION: {len(checks)-n_fail}/{len(checks)} checks passed ===", flush=True)
with open(os.path.join(OUT, "reproduction_checks.json"), "w") as fh:
    json.dump([dict(name=n, got=g, want=w, ok=bool(o)) for n, g, w, o in checks], fh, indent=2)
sys.exit(1 if n_fail else 0)
