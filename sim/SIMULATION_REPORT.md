# v4.4 smart cow collar — simulation report (real recorded cow data)

**Date of run:** 1 Dec 2026. **Code:** `reproduce_v43.py`
(baseline), `simulate_v44.py` (classifier + wake state machine +
gated counterfactual), `analytic_v44.py` (brown-out / guard / bleed /
power / payload). **Outputs:** `outputs/` (metrics JSONs, feature
CSVs, wake-state JSON, analytic JSON, baseline reproduction).
**Nothing bought, ordered, paid, published, shared, or uploaded. The
v4.4 pack was NOT modified (0 files changed). No physical collar
exists — every number below is measured-from-simulation or calculated,
never a bench measurement.**

## 0. Headline

- **Baseline reproduction: 28/28 checks passed** (reproduce_v43.py
  re-runs the v4.3 pipeline — same code, same data): tree F1 0.772,
  forest 0.811, wake 195/195 bouts + 46.0% false wakes, ADC 0.94 mV,
  brown-out 2.961 V. Every new number below stands on that
  reproduction.
- **Grok's 10-tree forest does NOT reproduce:** 80.9% overall /
  70.6% rumination recall on our data (claimed 86% / 87%). It is
  barely better than the shippable depth-6 tree (79.6% overall,
  macro F1 0.772 vs 0.773) and worse than the 300-tree ceiling
  (84.0% / 0.811).
- **Grok's gating warning is REAL:** gating classification on the
  sleep state cuts rumination recall roughly in half in all three
  models (forest10 0.706 → 0.362; tree 0.810 → 0.430; forest300
  0.756 → 0.380). The v4.4 "never gate" rule is validated by this
  sim. Grok's exact figures (87% → 29%) are more extreme than
  ours, but the direction and the damage are the same.
- **C8 works, as claimed:** advert dip 0.339 → 0.195 V nominal
  (Grok 0.33 → 0.19 ✓); derated 0.582 → 0.338 V (Grok 0.59 → 0.34
  ✓). Chunked flash writes stay above 2.7 V at every cell voltage
  where flash is allowed.
- **Reed bleed with C8 is ~83 ms, not Grok's 46 ms.** His number
  used the 57 µF v4.3 capacitance; the v4.4 bulk is 104 µF. Still
  inside T4's ≤100 ms, but with 17 ms of margin, not 54 ms.
- **The guard still only engages after the usable budget is
  spent:** the low-battery flag trips at 87.5% DoD (2,362 mAh,
  9.0 yr at 30 µA) against a 1,890 mAh usable budget (7.2 yr).
  With derated caps the advert dip at the radio-off threshold sits
  12 mV above the module floor — the guard blindness is narrowed,
  not closed.
- **Wake state machine:** 9.51 wakes/h, 89.2% awake duty (Grok
  claimed 14.9/h and 81% — not reproduced; see §3). 42.1% of
  rumination windows are majority-asleep (Grok: 46% of bouts;
  our bout-level number is 29.6% for bouts ≥20 s).
- **Power:** 7.2 / 5.3 / 3.7 yr verified. Under the 7.2 µA module
  sleep the 12.5 Hz average is 36.2 µA — still over the T2 bar of
  35 µA (same as v4.3); the 400 kHz bit-bang target brings it to
  31.1 µA.
- **Activity byte:** 4 mg steps cut clipping 3.36% → 0.35% of adult
  windows (p99 801 mg) — a 10× reduction, not a removal (max
  1,178 mg still saturates at 255).
- **Heat/estrus: UNTESTED** (no labels). Adult lying: UNTESTED as
  a separate class (30.6 s total). Temperature byte: UNTESTED (no
  temperature channel in either dataset).

## 1. Datasets and method (same as v4.3-sim, extended)

Datasets (reused from `../v4.1-sim/data/`, not re-downloaded):
Japanese Black Beef Cow v2.0.0 (Zenodo 5849025, CC BY-NC-ND 4.0;
6 adult beef cows, Kionix KX122 neck-mounted, ±2 g, 25 Hz verified,
15.5 cow-hours, 197.1 labelled minutes) + ActBeCalf (Zenodo
13259482, CC-BY-4.0; 30 calves, 25 Hz verified, 27.4 h — calves,
supplement only).

- **12.5 Hz emulation:** causal 2nd-order Butterworth low-pass at
  ODR/4 = 3.125 Hz (the DW12 LP1 anti-alias bandwidth), then
  decimate by 2. The chip's real LP1 filter shape is not modelled —
  stated approximation.
- **Windows:** 10 s (the v4.4 firmware setting), non-overlapping,
  majority label, ≥50% labelled. 4 classes: walking (MOV), eating
  (FES+GRZ), rumination (RUS), resting (RES+REL). Windows whose
  majority label is anything else are kept for the standing
  reference but never scored.
- **Standing reference:** per-animal median gravity over ALL
  majority windows (including unmapped-label ones) — the field
  collar's 14-day baseline sees every minute. Same definition as
  v4.1-sim v2 (the v4.3 sim showed the definition matters).
- **Features per window (S4 spec + v2 carry-overs):** posture means
  (gnorm x/y/z), mag_std, sma, tilt vs the unsupervised reference,
  chew_peaks_min, steps_min, jaw-band 0.8–1.5 Hz fraction (Z and
  mag), >3 Hz fraction (Z and mag), dominant frequency (Z,
  0.5–5 Hz), VeDBA mean, ODBA mean. 15 features.
- **Models:** (a) RandomForest, 300 trees (the accuracy ceiling,
  NOT shippable); (b) single DecisionTree, max_depth=6,
  min_samples_leaf=20 (the shippable on-collar model); (c)
  RandomForest, 10 trees, max_depth=6, min_samples_leaf=20 —
  Grok's claimed model (brief §0 / §2.2). All default class weights.
- **Held-out:** LOCO over the 6 adult cows (models fit on TRAIN
  cows only); calves fixed 20/10 split. Pooled P/R/F1 per class +
  overall accuracy + macro F1 + per-fold F1 ranges.
- **Wake state machine:** DW12 activity/inactivity logic on the
  per-axis-max dynamic series (sample minus trailing 1 s mean,
  datasheet §3.2.4). Sleep entered after 512 consecutive
  below-threshold samples (SLEEP_DUR=1 → 512/ODR = 40.96 s at
  12.5 Hz); any above-threshold sample wakes. Starts awake.
- **Gated counterfactual:** a 10 s window that is >50% asleep is
  reported as "resting" regardless of the model. The v4.4 design
  NEVER gates — this run exists only to test Grok's warning.

## 2. Classifier results — held-out, adults (LOCO pooled)

### 2.1 Headline: 10 s windows, 12.5 Hz (the v4.4 default)

| Model | Acc | Macro F1 | Walking P/R/F1 (n) | Eating P/R/F1 (n) | Rumination P/R/F1 (n) | Resting P/R/F1 (n) |
|---|---|---|---|---|---|---|
| Forest (300 trees) | 0.840 | **0.811** | 0.847/0.814/**0.830** (204) | 0.886/0.667/**0.761** (105) | 0.799/0.756/**0.777** (221) | 0.845/0.908/**0.875** (617) |
| **Forest (10 trees, Grok)** | **0.809** | **0.773** | 0.822/0.745/**0.781** (204) | 0.787/0.667/**0.722** (105) | 0.761/0.706/**0.732** (221) | 0.823/0.891/**0.856** (617) |
| **Tree (depth 6, shippable)** | **0.796** | **0.772** | 0.819/0.730/**0.772** (204) | 0.807/0.676/**0.736** (105) | 0.694/0.810/**0.747** (221) | 0.830/0.833/**0.832** (617) |

Always-predict-resting baseline accuracy: 0.538. Every model beats
it by a wide margin.

**Grok's 86% / 87% does not reproduce on our data.** The 10-tree
forest scores 80.9% overall and 70.6% rumination recall — 5 points
of accuracy and 16 points of rumination recall below Grok's claim.
Likely causes (same as the v4.3 comparison): Grok's sim used 50%-
overlap windows (1,535 windows vs our 1,147), 8-byte summary
features, and added 4.5 mg RMS noise; ours uses non-overlapping
majority windows, 15 features, no added noise. Grok's sim files
are not in Drive (plots only), so their exact pipeline cannot be
re-run here — the discrepancy is reported, not resolved.

**The 10-tree forest is barely better than the single tree.**
Macro F1 0.773 vs 0.772; accuracy 0.809 vs 0.796. The tree's
rumination recall (0.810) is actually HIGHER than the forest10's
(0.706). If the collar can only run one small model, the depth-6
tree is at least as good as Grok's 10-tree forest on this data —
and far simpler to implement and verify. The 300-tree forest
remains the ceiling (0.811), 0.038 above the tree.

Per-fold F1 ranges (12.5 Hz, 10 s, forest10): walking 0.615–0.870,
eating 0.0–0.968, rumination 0.0–0.862, resting 0.702–0.975. The
0.0 folds: cow3 has no eating windows (structural); cow5/cow6
have no rumination windows (structural); **cow1's rumination 0.0
is a genuine failure — 7 rumination windows, all missed, in ALL
three models** (forest300 and tree6 also score 0.0 on cow1
rumination). Among folds WITH positives the spread is still wide
(eating ~0.49–0.97, rumination ~0.52–0.89): models calibrated on
5 cows do not transfer uniformly to a 6th. Quote the range, not
just the pooled number.

### 2.2 25 Hz comparison

| Model | 25 Hz Acc | 25 Hz macro F1 | Rumination P/R/F1 |
|---|---|---|---|
| Forest (300 trees) | 0.854 | **0.825** | 0.820/0.790/**0.805** |
| Forest (10 trees) | 0.835 | **0.797** | 0.771/0.785/**0.778** |
| Tree (depth 6) | 0.823 | **0.794** | 0.783/0.758/**0.770** |

12.5 Hz costs ~0.01–0.02 macro F1 vs 25 Hz in every model
(forest10 −0.024, tree −0.022, forest300 −0.014). Same conclusion
as v4.3: the 25% current saving is worth it.

### 2.3 Calves (supplement, fixed 20/10 split)

Forest10: accuracy 0.834, macro F1 0.431; eating 0.737, resting
0.901, walking 0.088, **rumination 0.0 — not validated** (same as
v4.3; the tree scores 0.445 macro F1 with rumination 0.0 too).
Calf rumination stays unproven.

### 2.4 The gated counterfactual — Grok's warning is real

| Model | Rumination recall ungated → gated | Rumination F1 ungated → gated | Accuracy ungated → gated | Macro F1 ungated → gated |
|---|---|---|---|---|
| Forest (10 trees) | 0.706 → **0.362** | 0.732 → **0.466** | 0.809 → 0.750 | 0.773 → 0.697 |
| Tree (depth 6) | 0.810 → **0.430** | 0.747 → **0.497** | 0.796 → 0.736 | 0.772 → 0.701 |
| Forest (300 trees) | 0.756 → **0.380** | 0.777 → **0.487** | 0.840 → 0.769 | 0.811 → 0.725 |

Gating on the sleep state roughly halves rumination recall in
every model (gated TP: forest10 80/221, tree 95/221, forest300
84/221 — the asleep rumination windows are all reported as
resting). Grok's exact figures (87% → 29%) are more extreme than
ours (our ungated recalls are 0.71–0.81, not 0.87; our gated
recalls are 0.36–0.43, not 0.29), but the warning is confirmed in
direction and in damage: **a firmware that gates classification
on INT1/the sleep state would lose about half of all rumination
minutes.** The v4.4 "never gate" rule (§2.2) is the right call,
and this sim is the evidence for it. Walking and eating recalls
are unchanged by gating (their windows are never majority-asleep);
resting precision falls (asleep rumination/eating windows are
mislabelled resting).

Confusion (forest10, 12.5 Hz, 10 s, ungated): the main error is
rumination ↔ resting (49 of 221 rumination windows called
resting; 67 of 617 resting windows called rumination) and eating ↔
resting/walking (35 eating called resting, 10 called walking).
Same pattern as v4.3 and Grok.

## 3. Wake-up / sleep state machine (T3/T5, simulation part)

Model: WAKE_UP_THS = 62.5 mg per-axis (WK_THS=2), WAKE_DUR = 1
sample, SLEEP_DUR = 1 → 512/ODR = 40.96 s of below-threshold
dynamic accel to enter sleep. Dynamic = sample minus trailing 1 s
mean (causal HP approximation of the DW12 activity path,
datasheet §3.2.4). 15.46 cow-hours of adult data.

| Quantity | This sim | Grok's claim (brief §2.2) | Verdict |
|---|---|---|---|
| Wakes/hour | **9.51** (147 events) | 14.9 | NOT reproduced — mine is lower |
| Awake duty | **89.2%** | 81% | NOT reproduced — mine is higher |
| Rumination windows majority-asleep | **42.1%** (93/221) | 46% of bouts | Close at window level |
| Rumination bouts (≥20 s) majority-asleep | **29.6%** (8/27) | 46% | Lower at bout level |
| Resting windows majority-asleep | 16.3% (100/615) | — | — |
| Eating windows majority-asleep | 6.2% FES, 0% GRZ | — | — |
| Walking windows majority-asleep | 0% (0/204) | — | — |

Why the wakes/hour and awake-duty numbers differ from Grok's is
not resolvable from the material in Drive — Grok's sim files are
not there (plots only), so their state-machine details (HP filter
shape, sleep-entry counting, time base) cannot be re-run. The
direction agrees (frequent wakes on a live cow; the collar is
awake most of the time), and the numbers that matter for the
design decision — the asleep fractions and the gating damage in
§2.4 — are measured directly from the same data and are robust:
re-reading SLEEP_DUR as (16+512)/ODR = 42.24 s instead of 512/ODR
= 40.96 s moves wakes/hour 9.51 → 8.67 and rumination windows
42.1% → 41.6% (checked as a sensitivity — immaterial).

**Reading:** at 62.5 mg the chip wakes often on a live cow
(~10×/h) and spends ~11% of the time asleep — but that 11% is
concentrated in rumination (42% of rumination windows are
majority-asleep, mean asleep fraction 0.415) because a ruminating
cow chews quietly for minutes at a time. That is exactly why
gating is dangerous (§2.4). The "0 false wakes in 10 min still"
bench bar is NOT testable on cow data — a live cow is never
motionless for 10 min; the sim measures the harder field bar, and
the bench version (motionless pod) is a different, easier test.
The 0.5 s power-up blank and reed 20/20 recovery are
firmware/bench items — NOT tested here.

## 4. Brown-out with C8 (T7, simulation part)

**Method:** exact RC step solution, periodic steady state (same as
v4.3-sim/adc_brownout.py). Cell Voc(DoD) STATED model from v4.3.
TX 10 mA × 2 ms every 10 s; flash write 6 mA × 10 ms (v4.3) and
chunked 5 × (6 mA × 2 ms, 50 ms sleep) (v4.4). Cdec v4.4 = C1 47 +
C2 10 + C8 47 = 104 µF nominal. X5R DC-bias derating: STATED
central assumption 55% retained (swept 50–100%); Grok's derated
2.41 V at 57 µF implies ~54% retained, consistent.

### 4.1 Advert dip — C8 verified against Grok's numbers

| Case (3.0 V, 300 Ω, 10 mA/2 ms) | Vmin | Dip | Grok's claim | Verdict |
|---|---|---|---|---|
| 57 µF nominal (v4.3) | 2.661 V | 0.339 V | 2.66 V / 0.33 V | ✓ reproduced |
| 104 µF nominal (v4.4) | 2.805 V | 0.195 V | 0.19 V dip | ✓ reproduced |
| 57 µF derated 55% | 2.418 V | 0.582 V | 2.41 V / 0.59 V | ✓ reproduced |
| 104 µF derated 55% | 2.662 V | 0.338 V | 0.34 V dip | ✓ reproduced |

At 3.3 V / 300 Ω: 104 µF dips to 3.105 V (0.195 V); 57 µF to
2.961 V (0.339 V — the v4.3 reproduction). Derating sweep at
3.0 V / 300 Ω: 50% retained → 104 µF Vmin 2.631 V; 60% →
2.688 V; 70% → 2.729 V. The dip stays under 0.40 V across the
whole sweep with C8.

### 4.2 Flash writes — chunking works

| Case (300 Ω) | Full 10 ms write Vmin | Chunked 5×2 ms Vmin | Below 2.70 V? |
|---|---|---|---|
| Voc 3.3 V, 104 µF nominal | 2.800 V | **3.153 V** | No |
| Voc 3.3 V, 104 µF derated | 2.500 V | **3.083 V** | No |
| Voc 3.3 V, 57 µF nominal | 2.498 V | 3.082 V | No |
| Voc 3.3 V, 57 µF derated | 2.118 V | 2.945 V | No |
| Voc 3.0 V, 104 µF nominal | 2.500 V | **2.853 V** | No |
| Voc 3.0 V, 104 µF derated | 2.200 V | **2.783 V** | No |
| Voc 3.0 V, 57 µF derated | 1.818 V | 2.645 V | **Yes** |

Grok's "flash write dips to 1.80–2.20 V" matches the derated
full-write cases (1.82 V at 3.0 V / 57 µF derated; 2.12 V at
3.3 V / 57 µF derated) — consistent, though their range as stated
(without a Voc) spans two different cell voltages. The v4.4
combination — C8 + chunking — keeps every flash pulse above
2.70 V at every cell voltage where flash is allowed (≥3.30 V
resting): worst allowed case is 3.083 V (derated, 3.3 V). The
only below-floor chunked case in the table is the one the guard
already forbids (3.0 V resting, flash not allowed below 3.30 V).

### 4.3 The guard — thresholds, and the blindness that remains

Resting Voc vs the v4.4 thresholds (STATED Voc(DoD) model):

| Threshold | Trips at | mAh used | Years at 30 µA | vs the 1,890 mAh usable budget |
|---|---|---|---|---|
| Low-battery flag, no flash writes (< 3.30 V) | 87.5% DoD | 2,362 | 9.0 yr | **+472 mAh / +1.8 yr past usable** |
| Resume above 3.10 V | 92.5% DoD | 2,498 | 9.5 yr | +608 mAh / +2.3 yr |
| Radio off (< 3.05 V) | 93.75% DoD | 2,531 | 9.6 yr | +641 mAh / +2.4 yr |

(v4.3 for comparison: flag 3.10 V at 92.5% DoD, radio off 2.90 V
at 95.5% DoD — the v4.4 thresholds are earlier, but still late.)

**The guard still only engages after the usable budget is
spent.** The Li-SOCl₂ Voc curve is flat at 3.6 V until 80% DoD
(2,160 mAh), so no resting-voltage threshold can warn early —
the flag is a last-resort protector, not an early warning. The
collar's 7.2-year planning life (1,890 mAh) ends before the flag
ever trips, on this cell model. If Raju wants an early low-battery
warning, it has to come from coulomb counting or a timed
replacement schedule, not from the voltage thresholds.

**Dip while the radio is on (300 Ω, advert 10 mA/2 ms):**

| Resting Voc | Vmin, 104 µF nominal (margin over 2.70 V) | Vmin, 104 µF derated (margin) |
|---|---|---|
| 3.30 V | 3.105 V (+405 mV) | 2.962 V (+262 mV) |
| 3.10 V | 2.905 V (+205 mV) | 2.762 V (+62 mV) |
| 3.05 V (radio-off edge) | 2.855 V (+155 mV) | **2.712 V (+12 mV)** |

The advert dip crosses the 2.70 V module floor at resting Voc
2.89 V (nominal caps) and 3.03 V (derated caps). The radio turns
off below 3.05 V resting — so with derated caps the crossing
point sits just 20 mV below the radio-off threshold. **The guard
blindness is narrowed, not closed:** with derated caps, a cell at
resting 3.05–3.10 V sags to within 12–62 mV of the module floor
during every advert, and the guard (which reads the resting
voltage before the advert) sees nothing wrong. Nominal caps give
155–205 mV of margin at the same voltages. In Safer, the TPS3839
(2.93 V nominal, band 2.857–2.974 V) starts tripping on advert
pulses at resting Voc ≲3.1 V (nominal caps) and ≲3.2 V (derated
caps) — it would shut the radio down on pulses while the guard
still reads a healthy resting voltage. That is the supervisor
doing its job, but it means Safer's radio can go quiet on a cold
cell earlier than the guard's 3.05 V radio-off threshold suggests.

**Rail recovery (the 50 ms ignore rule):** at 300 Ω, τ = Rint ×
Cdec = 31.2 ms with 104 µF (was 17.1 ms at 57 µF). A sample taken
exactly 50 ms after TX is only 80% recovered — 20% of the dip
remains (≈39 mV nominal / ≈68 mV derated at 3.0 V). In practice
the guard samples ~10 s after the previous advert, so it rarely
matters — but a firmware sample taken 50 ms after TX on a cold
cell is still tens of mV low, and the 50 ms rule is not the full
recovery the brief's wording suggests.

## 5. Reed bleed reset (T4, simulation part)

**Method:** RC discharge VDD(t) = V0·exp(−t/(R·C)); bleed R =
R15 1 kΩ + Q3 Rds(on) ~10 Ω (STATED); no-bleed drains at the
module sleep current only (3 µA, STATED).

| Case | Time to UVLO 1.63 V | T4 bar (≤100 ms) |
|---|---|---|
| v4.4 (104 µF) from 3.6 V | **83.2 ms** | Pass (17 ms margin) |
| v4.4 (104 µF) from 3.3 V | 74.1 ms | Pass |
| v4.4 (104 µF) from 3.0 V | 64.1 ms | Pass |
| v4.3 (57 µF) from 3.6 V | 45.2 ms | Pass |

**Grok's 46 ms does not include C8.** His number is the 57 µF
v4.3 figure (my 45.2 ms reproduces it). The v4.4 bleed is ~83 ms
— the extra 47 µF nearly doubles the discharge time. It still
passes T4, but the margin is 17 ms, not 54 ms. (A 0.5 s magnet
swipe still resets cleanly; a 2 s swipe was already fine.)

No-bleed comparison (module sleep 3 µA only): v4.4 takes **68.3 s**
from 3.6 V and **47.5 s** from 3.0 V (v4.3: 37.4 s / 26.0 s).
C8 makes the no-bleed case worse — the bleed FET matters more in
v4.4, not less.

Cell current with the magnet held: **3.6 µA at 3.6 V** (3.3 µA at
3.3 V, 3.0 µA at 3.0 V) — R9 1 MΩ only; Q3 gate draws nA; the
divider draws nothing (VDD is discharged). Within T4's ≤4 µA.

/Q2_G gate capacitance: Ciss 50 pF (LCSC page) + ~20 pF strays
on a 1 MΩ pull-down gives τ ≈ 70 µs on the /Q2_G fall when the
reed opens. The reed close drives the node through the contact
(~Ω, ns). Q2's turn-on stays ≈1 ms as the brief claims — the
gate capacitance does not slow it materially.

## 6. ADC sampling — C7 unchanged (S1, analytic)

Unchanged from v4.3 (same C7, same divider): kickback residual
0.72 mV + settle residual 0.22 mV ≈ **0.94 mV worst case ≈ 1 LSB**
(12-bit, Cs = 4 pF Grok's assumption, stray 5 pF). The 45 ms
wait is sufficient (12-bit settling needs 41.6 ms). Reproduced
in the baseline step (28/28). The battery byte (10 mV steps) is
unaffected.

## 7. Power budget cross-check

Recomputed from `v4.4-pcb/POWER_BUDGET.md`'s own inputs
(1,890 mAh usable):

| Mode | Average current | Life | Margin over 12 months |
|---|---|---|---|
| 12.5 Hz, 10 s adverts (default) | 30 µA | 63,000 h = **7.2 yr** | 6.0× |
| 25 Hz, 10 s adverts | 40.4 µA | 46,782 h = **5.3 yr** | 4.4× |
| 25 Hz, 2 s adverts | 58 µA | 32,586 h = **3.7 yr** | 3.1× |

Arithmetic verified. Guard settle: 45 ms / 10 s × 3 µA sleep =
**0.0135 µA** — the README's ≈0.1 µA is a conservative rounding
that also covers the wake/sample; a busy-wait would be +13.5 µA,
so the sleep-during-settle rule matters. Q3/R15 add 0 µA with
the reed open (verified in §5: no DC path).

**Sleep-current sensitivity (the biggest unknown, same as v4.3):**

| Module sleep assumed | Total @12.5 Hz | Life | T2 avg bar (≤35 µA) |
|---|---|---|---|
| 1 µA (chip deep sleep) | 30.0 µA | 7.2 yr | Pass |
| 7.2 µA (module deep sleep, no broadcast — datasheet) | **36.2 µA** | 6.0 yr | **Fail** |
| 50.58 µA (module deep sleep WITH 1 s broadcast — bound only) | 79.6 µA | 2.7 yr | Fail |

Under the 7.2 µA figure the 12.5 Hz average is 36.2 µA — just
over the T2 bar of 35 µA (and 46.6 µA vs the 45 µA bar at 25 Hz).
The 400 kHz bit-bang target brings it back to **31.1 µA** /
36.6 µA. The bit-bang speed decides the T2 pass, not just the
battery life. Grok's "worst stack 2.1 yr" is consistent with the
bound case at 25 Hz + 2 s adverts (25 Hz, 2 s, 50.58 µA sleep
≈ 107 µA → 2.0 yr) — it uses the bound figure that already
includes broadcasts, so it double-counts the advert line; the
realistic worst case is the 7.2 µA row (6.0 yr at 12.5 Hz).

## 8. Payload fit

Legacy BLE advertisement, 31-byte AdvData limit. Same 12-byte
payload as v4.3: Flags 3 B + Manufacturer Specific Data 16 B =
**19 bytes — fits, 12 spare.** A 16-bit Service UUID costs 4
more (total 23) — still fits. Company ID needed for production
(0xFFFF is test-only).

Activity byte (byte 7), measured from the 12.5 Hz 10 s feature
frame:

| | Adults (n=3,426) | All windows (n=13,282) | Grok's claim |
|---|---|---|---|
| p50 / p90 / p99 VeDBA | 86 / 262 / **801 mg** | 78 / 269 / 695 mg | p99 937 mg |
| Clip at 2 mg steps (max 510 mg) | **3.36%** | 2.77% | 4.1% |
| Clip at 4 mg steps (max 1,020 mg) | **0.35%** | 0.09% | — |
| Max VeDBA | 1,178 mg | 1,178 mg | — |

Grok's clip figures (4.1% / p99 937 mg) run higher than both my
measurements (adults 3.36% / 801 mg; all windows 2.77% /
695 mg) — same direction, exact figures differ (likely a
different VeDBA definition or window set; their sim files are
not in Drive). **The 4 mg step cuts clipping ~10× but does not
remove it:** 0.35% of adult windows still exceed 1,020 mg and
saturate at 255 (max 1,178 mg). That is a small, acceptable
saturation — the byte still carries the activity signal — but
"removes the clipping" overstates it.

Temperature byte (byte 8): **UNTESTED.** Neither dataset has a
temperature channel (KX122/AX3 accelerometers only), so the
DW12 OUT_T trend-only behaviour (±15 °C offset, die temperature)
cannot be validated from cow data. It is a datasheet figure.
Do not use it for alarms or absolute °C without a per-unit
calibration (README §3.4 already says this).

## 9. Acceptance tests T1–T9 — verdicts (v4.4 brief §8)

| Test | Verdict from this simulation | What it needs next |
|---|---|---|
| T1 Footprint 1:1 print | **Not testable in simulation.** | Real parts + 1:1 print. |
| T2 Bench sleep current | **Not measured — planning figures cross-checked only.** Budget arithmetic verified; 12.5 Hz average is 36.2 µA vs the 35 µA bar under the 7.2 µA sleep figure (§7). | Assembled board + PPK2/µCurrent. |
| T3 Cold-cell brown-out | **Simulated (circuit model) — C8 + chunking verified, guard blindness narrowed not closed.** Advert dip 0.339 → 0.195 V nominal (§4.1); chunked writes stay above 2.70 V where flash is allowed (§4.2); guard trips only after the usable budget is spent and cannot see the in-pulse sag (§4.3). No flash corruption / supervisor trip / radio stop was measured — bench-only. | Bench: supply ramp 3.6→2.5 V with 10 mA TX pulses + flash chunks, 300 Ω series resistor. |
| T4 Magnet reset time | **Simulated (RC model) — passes with less margin than Grok claimed.** 83.2 ms from 3.6 V vs T4's ≤100 ms (§5); cell current 3.6 µA ≤ 4 µA. The 0.5 s / 2 s / 10 s swipe behaviour and 20/20 resets are bench-only. | Assembled board + scope + magnet. |
| T5 Wake | **Simulated (live-cow model) — detection perfect, false wakes as in v4.3.** State machine: 9.51 wakes/h, 89.2% awake duty (§3). The bench version (motionless pod, 0 false wakes in 10 min) is a different, easier bar and is not what this sim measures. WK_THS=4 (125 mg) remains the bench-tune starting point (v4.3 sweep). The 0.5 s power-up blank is NOT tested here. | Bench: assembled board, tap/step stimulus, 10 min stationary, reed cycling. |
| T6 IP67 soak | **Not testable in simulation.** | Printed case + assembled board + cell. |
| T7 Breakaway | **Not testable in simulation.** | Bought strap + POM buckle on a scale/load cell. |
| T8 BLE range | **Not testable in simulation.** | Assembled board + gateway receiver, field test. |
| T9 Payload check | **Simulated (data model) — activity byte verified, temperature byte not.** 4 mg steps cut clipping to 0.35% of adult windows (§8); 12-byte layout fits the 31-byte advert with 12 spare. Temperature trend-only is UNTESTED. | Assembled board + receiver; per-unit temperature calibration. |

**No acceptance test is claimed "passed" by this simulation.**
The simulated parts are: the classifier (held-out, §2), the wake
state machine and the gating counterfactual (§2.4, §3), the ADC
fix (§6), the brown-out transient response and the guard logic
(§4), the reed bleed (§5), the power-budget arithmetic (§7) and
the payload fit (§8).

## 10. What changed vs the v4.3 sim (and what did not)

- **Grok's 10-tree forest tested and not reproduced** (80.9% /
  70.6% vs claimed 86% / 87%). The shippable depth-6 tree matches
  it on this data — the forest10 is not the better small model.
- **The gating warning tested and confirmed** — rumination recall
  roughly halves when classification is gated on the sleep state,
  in all three models. The v4.4 "never gate" rule is validated.
- **C8 + chunked writes verified against Grok's numbers** (dip
  0.339 → 0.195 V nominal, 0.582 → 0.338 V derated — both match).
- **Reed bleed re-derived with C8: 83 ms, not 46 ms** — Grok's
  figure used the v4.3 capacitance. Still passes T4.
- **Guard thresholds simulated against the discharge curve:**
  they trip later than the usable budget ends (§4.3) — a finding
  the v4.3 sim did not state this way.
- **Activity byte re-measured:** 4 mg steps cut clipping 10× but
  do not remove it (0.35% still saturate).
- **Unchanged:** datasets, held-out discipline (LOCO adults, fixed
  calf split), unsupervised standing reference, the untestable list
  (heat, calving, temperature, BLE, battery, adult lying), and the
  per-cow transfer warning — models calibrated on 5 cows do not
  transfer uniformly to a 6th (cow1's 7 rumination windows are
  missed by every model).

## 11. Open items for firmware / bench (from this sim)

1. **Ship the depth-6 tree, not the 10-tree forest** — on this
   data they are equal (macro F1 0.772 vs 0.773) and the tree is
   simpler; or re-test the forest10 on Grok's own pipeline if the
   86% claim needs settling. Do not ship the LOCO-medians as
   constants — per-herd re-fit is still required.
2. **Never gate classification on INT1/the sleep state** (§2.4) —
   this sim is the evidence. Log windows during "sleep" so the
   field data can prove the ungated path works.
3. **Bench-tune WAKE_UP_THS starting at WK_THS=4 (125 mg)**,
   WAKE_DUR=1; confirm the false-wake rate on a real resting cow
   and the 0.5 s power-up blank. SLEEP_DUR=1 (40.96 s) is the
   nearest legal value to "~30 s" — the 42.24 s reading moves
   nothing (checked).
4. **T2 must split the residual:** measure module sleep current
   (1 vs 7.2 µA question), the FIFO burst time/current at the real
   bit-bang rate — the 400 kHz target decides the T2 pass bars.
5. **T3 bench:** the derated-cap margin at the radio-off
   threshold is 12 mV (§4.3) — test with a real cold cell
   (300 Ω series resistor, ramp 3.6→2.5 V) and with derated
   capacitors, not just nominal ones.
6. **T4 bench:** the bleed margin is 17 ms at 3.6 V (§5) — scope
   it on the real board; a slower-than-modelled Q3 turn-on or a
   larger bulk capacitance would eat the margin.
7. **Guard thresholds cannot warn early** (§4.3) — if Raju wants
   a low-battery warning before the last ~10% of cell life, it
   needs coulomb counting or a timed replacement schedule, not
   voltage thresholds.
8. **Heat/estrus and calving rules need labelled events on real
   cows** before any alert is sent. Adult lying needs adult-cow
   lying data (the primary set has 30.6 s). Temperature needs a
   per-unit calibration before the byte means anything absolute.
