# v4.4 smart cow collar — simulation (real recorded cow data)

**Date of run:** 1 Dec 2026. **Code:** `reproduce_v43.py` (baseline
reproduction), `simulate_v44.py` (classifier + wake state machine +
gated counterfactual), `analytic_v44.py` (brown-out / guard / bleed /
power / payload). **Outputs:** `outputs/` (metrics JSONs, feature
CSVs, wake-state JSON, analytic JSON, baseline reproduction).
**Nothing bought, ordered, paid, published, shared, or uploaded. The
v4.4 pack was NOT modified (0 files changed — verified by mtime). No
physical collar exists — every number below is measured-from-simulation
or calculated, never a bench measurement.**

## How to run
```bash
python3 reproduce_v43.py     # step 0: re-runs the v4.3 pipeline, 28 checks
python3 simulate_v44.py      # classifier + wake state machine (12.5 + 25 Hz)
python3 analytic_v44.py      # brown-out / guard / bleed / power / payload
```
Requires numpy, pandas, scipy, scikit-learn (same environment as
v4.3-sim). Datasets are reused from `../v4.1-sim/data/` (not
re-downloaded): Japanese Black Beef Cow v2.0.0 (Zenodo 5849025, CC
BY-NC-ND 4.0 — non-commercial; 6 adult beef cows, 25 Hz, 15.5
cow-hours) + ActBeCalf (Zenodo 13259482, CC-BY-4.0; 30 calves, 25 Hz,
27.4 h — calves are a supplement, not adults).

## What this sim tested (v4.4 changes)
1. **C8 second 47 µF (104 µF total VDD bulk)** — brown-out analytic
   model, same exact-RC method as v4.3-sim, nominal + X5R-derated.
2. **New battery guard** (flag < 3.30 V, radio off < 3.05 V, resume
   > 3.10 V, chunked flash writes ≤2 ms / ≥50 ms sleep) — simulated
   against the declining-cell profile; reports when the thresholds
   trip and whether the in-pulse sag stays above 2.7 V while the
   radio is on.
3. **Reed bleed reset (Q3 2N7002 + R15 1 kΩ)** — RC discharge time
   to UVLO, no-bleed comparison, held cell current, /Q2_G gate
   capacitance.
4. **Classifier with the v4.4 register setup** — continuous 12.5 Hz
   sampling, classification on EVERY 10 s window, never gated; the
   depth-6 tree, Grok's 10-tree depth-6 forest, and the 300-tree
   ceiling, all held-out LOCO on the 6 adults.
5. **Wake with SLEEP_DUR=1 (40.96 s) at 62.5 mg** — state machine,
   wakes/hour, awake duty, asleep fraction by label, and the GATED
   counterfactual (classification gated on the sleep state) to test
   Grok's "87% → 29%" warning. The v4.4 design does NOT gate — the
   gated run exists only to check the warning.
6. **Payload bytes** — activity byte in 4 mg steps (clip rate
   measured from the data); temperature byte trend-only (UNTESTED —
   no temperature channel in either dataset).
7. **Power budget cross-check** — recomputed from
   `v4.4-pcb/POWER_BUDGET.md`; Q3/R15 0 µA; guard settle +≈0.1 µA.

## Headline results (see SIMULATION_REPORT.md for the full tables)
- Baseline reproduction: **28/28 checks passed** (tree F1 0.772,
  forest 0.811, wake 195/195 + 46.0% false wakes, ADC 0.94 mV,
  brown-out 2.961 V — all reproduced exactly).
- **Grok's 10-tree forest does NOT reproduce:** 80.9% overall /
  70.6% rumination recall on our data (claimed 86% / 87%). It is
  barely better than the shippable depth-6 tree (79.6% / 0.772
  macro F1 vs 80.9% / 0.773).
- **Grok's gating warning is REAL:** gating classification on the
  sleep state cuts rumination recall roughly in half in all three
  models (forest10 0.706 → 0.362; tree 0.810 → 0.430; forest300
  0.756 → 0.380). The v4.4 "never gate" rule is validated.
- **C8 works:** advert dip 0.339 → 0.195 V nominal (Grok 0.33 →
  0.19 ✓); derated 0.582 → 0.338 V (Grok 0.59 → 0.34 ✓).
  Chunked flash writes stay above 2.7 V at every allowed cell
  voltage.
- **Reed bleed with C8 is ~83 ms, not Grok's 46 ms** (his number
  used the 57 µF v4.3 capacitance). Still inside T4's ≤100 ms, but
  with 17 ms of margin, not 54 ms.
- **The guard still only engages after the usable budget is spent:**
  the flag trips at 87.5% DoD (2,362 mAh, 9.0 yr at 30 µA) vs the
  1,890 mAh usable budget (7.2 yr). With derated caps the advert
  dip at the radio-off threshold sits 12 mV above the module floor
  — the guard blindness is narrowed, not closed.
- **Power:** 7.2 / 5.3 / 3.7 yr verified. Under the 7.2 µA module
  sleep the 12.5 Hz average is 36.2 µA — still over the T2 bar of
  35 µA (same as v4.3); the 400 kHz bit-bang target brings it to
  31.1 µA.
- **Activity byte:** 4 mg steps cut clipping 3.36% → 0.35% of adult
  windows (p99 801 mg) — a 10× reduction, not a removal (max
  1,178 mg still saturates).

## Bugs found and fixed mid-run
1. **`simulate_v44.py` — gating-mask alignment (caught before
   running).** The asleep fractions were first attached to the
   primary frame AFTER the 4-class filter, but the replayed window
   grid covers ALL majority windows (including unmapped-label ones),
   so the fractions would have been misaligned for any cow with
   unmapped windows. Fixed: attach before filtering. A per-cow
   row-count assert in `main()` guards the replay.
2. **`analytic_v44.py` — sloppy line in `payload_section`.**
   `vals = np_sorted = sorted(vals)` worked but was confusing;
   rewritten as a clean `np.array(sorted(vals))`. No numbers changed.
3. **SLEEP_DUR encoding ambiguity (checked, immaterial).** The
   DW12 datasheet says default 0000 = 16/ODR and 1 LSB = 512/ODR.
   The brief (and the parent's verification) reads SLEEP_DUR=1 as
   512/ODR = 40.96 s; the alternative reading (16 + 512)/ODR =
   42.24 s was tested as a sensitivity: wakes/hour 9.51 → 8.67,
   rumination windows majority-asleep 42.1% → 41.6%. Immaterial.

## What is UNTESTED here
Heat/estrus (no labels); adult lying as a separate class (30.6 s
total — folded into resting); calf rumination (0.0, not validated);
temperature byte (no temperature channel in either dataset); BLE
range; IP67; breakaway; bench sleep current; the 0.5 s power-up
blank; reed 20/20 recovery; the "0 false wakes in 10 min still"
bench bar (a live cow is never motionless for 10 min — the sim
measures the harder field bar instead).
