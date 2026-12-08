# Smart Cow Collar v4.5 — power budget (planning figures, NOT measured)

ER14505 cell, **1,890 mAh usable**. Every number below is marked
**[datasheet]**, **[estimate]** or **[brief]** (the brief's planning figure,
carried, not re-derived). Nothing here is a bench measurement — T2 must
measure the real currents on an assembled board before ordering 30.

## Canonical assumption set (v4.5, B6 — the ONE set)

There is exactly one assumption set for lifetime, and it is this
one. Every lifetime figure in this document, the brief, and the
firmware README uses it:

- Usable capacity: **1,890 mAh** [brief].
- Default (12.5 Hz, 10 s adverts): **≈30 µA average → 7.2 yr**
  [estimate].
- 25 Hz, 10 s adverts: **≈40.4 µA → 5.3 yr** [estimate].
- 25 Hz, 2 s adverts (worst case): **≈58 µA → 3.7 yr** [estimate].
- Bench target (T2): **≤35 µA average at 12.5 Hz / 10 s adverts**
  (and ≤10 µA sleep).

**NOT this budget's numbers:** the brief §0 line "worst stack is
2.1 yr" is superseded — the worst case in this set is **3.7 yr**
at 25 Hz / 2 s. Grok's "17 µA (range 15–25 µA)" (his review only —
the string "17 µA" does not appear in the project's own files) is
also NOT this budget's number. If a figure elsewhere disagrees
with this section, this section wins and the other figure is stale.

## What v4.4 changes (vs v4.3)

- **Q3/R15 (magnet-reset bleed) add 0 µA with the reed open.** With the
  reed open, R9 holds /Q2_G at 0 V, so Q3 (2N7002) is OFF: its IDSS is nA
  at 3.6 V **[datasheet]**, and R15 draws nothing because /VDD_BLEED sits
  at VDD through R15 with no path to ground (Q3 off). With the reed closed
  (magnet held), Q3 turns ON and VDD discharges through R15 — but that is
  a deliberate reset, not a running cost, and the cell draw while held
  stays 3.6 µA (R9 only) **[estimate from Ohm's law]**. The v4.3 totals
  below are therefore unchanged by Q3/R15.
- **The v4.4 battery guard sleeps during the 45 ms VBAT settle, adding
  ≈0.1 µA, not +13.5 µA.** A busy-wait would cost +13.5 µA at 10 s
  adverts (brief §2.1); the guard sleeps (not busy-waits) with P31 held
  LOW in GPIO retention, so the settle costs only the sleep current over
  45 ms per sample. One guard sample per 10 s advert: 45 ms / 10 s ×
  ~2–3 µA sleep ≈ 0.01–0.02 µA, rounded to **≈0.1 µA** **[estimate]** to
  cover the wake/sample itself. The headline totals below are re-stated
  with this line added (it does not move the rounded totals).
- **C8 (second 47 µF) adds no DC current.** It is a decoupling capacitor
  on VDD; its leakage is nA **[estimate]**. It changes the pulse behaviour
  (cold-cell dip 0.33 → 0.19 V nominal, brief §0), not the average current.
- **The guard thresholds changed (see README §3.3):** low-battery flag and
  no flash writes below 3.30 V; radio off below 3.05 V, re-check every
  60 s, resume above 3.10 V. In the radio-off state the collar draws sleep
  current only (plus one 45 ms guard sample per minute) until the cell
  recovers above 3.10 V — that state is not in the headline totals, which
  assume a healthy cell.

## Headline totals (brief §5, [brief] — carried, arithmetic checked)

| Mode | Average current | Life on 1,890 mAh |
|---|---|---|
| 12.5 Hz sampling, 10 s adverts (default) | ≈30 µA | 1,890 / 0.030 = 63,000 h = **7.2 yr** |
| 25 Hz sampling, 10 s adverts | ≈40.4 µA | 1,890 / 0.0404 = 46,782 h = **5.3 yr** |
| 25 Hz sampling, 2 s adverts | ≈58 µA | 1,890 / 0.058 = 32,586 h = **3.7 yr** |

The 12-month target holds in every case (worst case 3.7 yr).

## Breakdown (12.5 Hz and 25 Hz, 10 s adverts)

| Contributor | @12.5 Hz | @25 Hz | Basis |
|---|---|---|---|
| LIS2DW12 LP1 sampling | 1.0 µA | 1.5 µA | **[datasheet]** LIS2DW12 DS11811 Rev 8 **Table 10** (not "Table 3" as the brief cites), 1.8 V typical, **LOW_NOISE=0**. If firmware sets LOW_NOISE=1, 25 Hz is 2.0 µA, not 1.5 µA — the firmware must set LOW_NOISE=0. |
| FIFO read (32-sample burst, bit-banged I2C) | ≈10 µA | ≈21 µA | **[estimate]** 32 samples × 6 bytes = 1,536 data bits + address/register overhead ≈ **1,760 bits** per read. At **200 kHz effective** bit-bang rate the read takes ≈8.8 ms; the MCU draws ≈3 mA while awake (estimate). One read per FIFO fill: 2.56 s @12.5 Hz, 1.28 s @25 Hz. 3 mA × 8.8 ms / 2.56 s = 10.3 µA; / 1.28 s = 20.6 µA. At 100 kHz the read takes twice as long and the cost roughly doubles — the budget would be ≈62 µA (brief S6). **The v4.1 budget's 4 µA for the FIFO read was wrong; the ≈22 µA figure is the corrected one.** Bench T2 must report the real burst time and current. |
| VBAT guard settle (v4.4, sleep during 45 ms) | ≈0.1 µA | ≈0.1 µA | **[estimate]** One sample per 10 s advert, 45 ms sleep + wake/sample. A busy-wait would be +13.5 µA — the firmware must SLEEP, not busy-wait (brief §2.1). |
| Q3/R15 bleed (reed open) | 0 µA | 0 µA | **[datasheet]** Q3 OFF with the reed open (IDSS nA); R15 has no DC path. See "What v4.4 changes". |
| Module sleep + advert (10 s) + classification | ≈18.7 µA | ≈18.3 µA | **[estimate]** Residual: total minus the lines above. The two residuals agree (≈18.5 µA) — as they should, since sleep, advert rate and classification are the same at both ODRs; the only rate-dependent terms are the sensor and the FIFO read. This is a cross-check on the model, not a measurement. It lumps together the PHY6252 deep-sleep current (v4.1 left this unresolved: 1 µA vs 50.58 µA — **measure it**, it dominates this line), one 10 s advert, and the S4 decision-tree classification on 10 s windows. Bench T2 must split this line. |
| **Total** | **≈30 µA** | **≈40.4 µA** | |

## 2 s adverts

At 2 s the advert fires 5× as often. Total ≈58 µA [brief]. The
advert-only part is ≈4.4 µA at 10 s (from the two equations
S + A = 18.3 µA @10 s, S + 5A = 35.9 µA @2 s, where S is
sleep + classification and A is one advert's average cost) — [estimate],
to be confirmed by T2. The 2 s mode is an option, not the default.

## Sleep (no advert) — the T2 pass bar

Brief §8 T2: sleep (no advert) ≤10 µA; average at 12.5 Hz + 10 s
adverts ≤35 µA; at 25 Hz ≤45 µA. The planning totals above (30 / 40.4 µA)
sit inside those bars. If the measured sleep is an order of magnitude out,
the first suspect is the PHY6252 sleep current (the unresolved 1 vs
50.58 µA from v4.1), then a firmware bug leaving P31 LOW (1.8 µA through
R13/R14) or the reed-hold path.

## What v4.3 removed from the budget (vs v4.1)

- Piezo wake path (U5 + R11/R12/R15/R16): **gone** — was ≈0.45 µA typ.
  (v4.3's R15 was a piezo-path resistor; v4.4 reuses the designator R15
  for the bleed resistor — different part, same reference.)
- NTC divider (TH1 + R7): **gone** — the LIS2DW12 embedded temp sensor
  replaces it. **Caveat [datasheet]: the embedded sensor has a ±15 °C
  offset and measures die temperature, not ambient — firmware must treat
  OUT_T as coarse/trend-only, or calibrate per unit.** The payload's
  temperature byte (S5) inherits this.
- TPS3839 supervisor (U6, Cheapest): **gone** — was ≈0 µA (supervisor Iq
  is sub-µA). Its loss is a protection loss, not a current saving: see the
  brown-out note in the README.
- Q1 reverse-polarity FET: **gone** (LINK1 copper link instead) — no
  current change (the FET's Rds(on) drop is gone, a few mV at µA loads).
- R9 10M → 1M: draws **3.6 µA only while the magnet is held on the reed**
  (3.6 V / 1 MΩ); at rest the reed is open and it draws nothing. [estimate
  from Ohm's law]

## Battery life vs the 12-month requirement

| Mode | Life | Margin over 12 months |
|---|---|---|
| 12.5 Hz, 10 s (default) | 7.2 yr | 6.0× |
| 25 Hz, 10 s | 5.3 yr | 4.4× |
| 25 Hz, 2 s | 3.7 yr | 3.1× |

Even the worst case (2 s adverts) clears 12 months by 3×. Cold cells
lose usable capacity (ER14505 is rated to −55 °C, but capacity falls at
low temperature and the internal resistance rises — the brown-out guard
in §3.3 is what protects the collar, not extra capacity). The 1,890 mAh
usable figure is the brief's; it is not a measured discharge on this
board.
