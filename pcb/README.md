# Smart Cow Collar v4.4 — manufacturing pack (BLE Coded PHY, PB-03F)

Generated 1 Dec 2026. KiCad 9.0.9. Forked from the finished v4.3 pack
(`../v4.3-pcb/`, untouched); v1/v2/v2.1/v3/v4/v4.1/v4.2 packs untouched.
This pack is the simulation-fix revision on v4.3 — Raju authorized the
build ("Yes, build v4.4"). Nothing in this pack has been bought, ordered,
paid, published, shared, or uploaded.

**Naming — read first.** This is OUR v4.4 (Muse lineage: v1 → v2 → v2.1 →
v3 → v4 → v4.1 → v4.3 → this revision). It is **NOT MooSense V4** — the
Drive folder "Smart Cow Collar / v4" already holds MooSense's V4. **Do not
write anything from this pack to Drive**, and do not confuse the two
designs.

**Internal file names kept as `cow_collar_v4`**: the KiCad project, Gerbers
zip, STEP, GLB and schematic files still carry the `cow_collar_v4` name
(renaming them would churn every generator script for no electrical
benefit). The pack version is v4.4 — folder `v4.4-pcb/`, silk
`COW COLLAR v4.4`, schematic title block rev 4.4. This is a known cosmetic
issue carried from v4.1/v4.2/v4.3, recorded here deliberately, not hidden.

## Status — BUILD COMPLETE, all quality gates pass (1 Dec 2026)
- **ERC:** 0 errors, 0 warnings (`mfg/ERC_report.txt`, KiCad 9.0.9).
- **DRC:** 0 violations, 0 unconnected pads, 0 footprint errors, 0
  schematic-parity issues (`mfg/DRC_report.txt`).
- **Routing:** 0 unrouted, 0 clearance violations (Freerouting 2.6.0,
  `kicad/route/fr.log`, final optimizer score 34.46, router score 1000.00,
  82 vias, 265 segments, 589.73 mm trace). **First build run passed all
  gates** — no DRC iteration was needed (v4.3 took 8 runs).
- **Netlist hand-checked** from `kicad/cow_collar_v4.net` (28 nets, 33
  components): new net /VDD_BLEED is Q3-3 + R15-2 only; /Q2_G is Q2-1 +
  Q3-1 + R9-1 + SW1-1; /VDD includes C8-1 and R15-1; /VBAT_SW is LINK1-1,
  Q1-3, Q2-3 (unchanged). Removed nets (PIEZO, PIEZO_REF, NTC_SENSE,
  NTC_EN, LED_G, LED_B) are all gone. /VBAT_EN is R14-2 + U1-3 only.
  /VBAT_ADC is C7-1, R13-2, R14-1, U1-19. /SUP_OUT is U1-13, U6-2 (Safer
  DNP). /TAMPER is C6-1, J2-1, R8-1, U1-5 (all DNP). NC pins: U1-1 (P15),
  U1-6 (P33), U1-9 (P16), U1-10 (P17), U1-12 (P0), U1-14 (NC), U1-18
  (P20) — all unconnected per the pin map.
- **Exports:** Gerbers zip (14 files, verified by listing, job file
  Finish = ENIG), schematic PDF, STEP, GLB, BOM_JLCPCB.csv /
  CPL_JLCPCB.csv / BOM_JLCPCB_Safer.csv / CPL_JLCPCB_Safer.csv /
  BOM_full.csv / BOM_priced.csv, 2D top/bottom PDF+PNG and 3D top/bottom
  PNG in `images/` (visually checked 1 Dec 2026: silk `COW COLLAR v4.4`,
  C1 + C8 side by side, Q3/R15 top-right, R13/C7/R14 stack left of U1,
  B.Cu pour + stitch vias, no bottom components). The 3D renders are
  isometric plots of the exported STEP (see `scripts/render_3d.py`); U1
  and SW1 have no 3D model in their footprints (v4.1 inheritance), so
  they correctly appear as empty pads in the renders — that is a model
  gap, not a missing part.
- **Case:** **VERDICT: CASE NOT NEEDED** — the v4.3 case is unchanged.
  2-part ASA case, STEP + STL for base and lid, gasket STEP,
  `cad/FIT_REPORT.md` (new-part clearances measured: tightest Q3 to the
  lid plug rim, 5.25 mm; all ≥0.5 mm), ~25.4 g at 30% infill. See "Case"
  below.
- **NOT YET DONE:** nothing ordered. The verify-before-ordering list below
  is still open. No bench test has been run (no assembled board exists).
- Rules used: 0.2 mm tracks (0.3 mm power), 0.15 mm clearance, 0.6/0.3 mm
  vias, 0.25 mm copper-to-edge — all inside JLCPCB standard capability.
  Measured DRC limits (30 Nov 2026): min track clearance 0.15 mm, min
  track width 0.15 mm, hole clearance 0.25 mm.

## Corrections to the brief (verification, 30 Nov 2026 — read first)

A verification agent checked every brief claim against the datasheets and
the live LCSC/JLCPCB pages on 30 Nov 2026, and the parent relayed the
results. The brief's numbers are **not** used where they conflict with
the verification.

1. **C8 is $0.0419 @100 (live LCSC), not $0.1021.** Brief §4 lists
   $0.1021 for C16780 — a jlcsearch snapshot price, not the live LCSC
   tier. The v4.4 cost model uses the live $0.0419 (same part/price as
   C1).
2. **Q3 is $0.0153 @50 (live LCSC), not $0.0173.** No @100 tier exists
   for C8545; @500 is $0.0116. The $0.0153 @50 tier is used for both
   quantities (conservative).
3. **R15 is $0.0010 @100 (live LCSC).** Brief §4 lists $0.0013 — same
   part/price as R4 in the v4.3 method.
4. **C8545 (2N7002) IS Basic on JLCPCB** — confirmed on
   jlcpcb.com/partdetail/C8545 ("Basic", PCBA Type "Economic and
   Standard", jlcsearch is_basic: true). Pinout confirmed: SOT-23 pin 1
   = Gate, pin 2 = Source, pin 3 = Drain (Vishay, ON Semi, NXP, Diodes
   Inc. datasheets all agree; the JSCJ datasheet PDF itself could not be
   text-fetched, so the JSCJ-specific drawing is still unconfirmed — the
   stock KiCad SOT-23 footprint pad numbering matches the
   industry-standard assignment, which is the visual check the verifier
   asked for).
5. **Grok's v4.3 cost baseline does NOT match our recomputed v4.3
   totals.** Grok's §4 cites ₹1,183 @100 / ₹1,091 @200 (Cheapest). Our
   v4.3 recomputed totals are ₹1,452 @30 / ₹884 @200 as published
   (₹1,414 @30 / ₹880 @200 restated on the corrected basis below).
   Grok's absolute v4.4 totals (₹1,128 @200 Cheapest) are therefore
   **not reused** — all v4.4 costs are re-derived from the v4.4 CSVs by
   hand and by script (see "Cost reconciliation").
6. **The brief's §4 delta (+₹44 @100 / +₹37 @200) is conservative.**
   On live prices the parts delta is only $0.0582/board (C8 $0.0419 +
   Q3 $0.0153 + R15 $0.0010), i.e. ≈₹7.7/collar. Our recomputed delta
   vs restated v4.3 is **+₹103 @30 / +₹29 @200** — the difference from
   the brief is the ENIG surcharge ($20/order @30 = ₹88.6/collar,
   $30/order @200 = ₹19.9/collar) plus the $1.53 feeder slot, which
   dominate at @30.
7. **LINK1 copper trace bridge NOT used.** The brief prefers a copper
   trace bridge in the layout for Cheapest (zero parts, no hand-fit).
   A copper bridge is permanent copper: it cannot be DNP in Safer, so
   on the single PCB that serves both variants it would bypass Q1's
   reverse-polarity protection whenever Q1 is fitted. LINK1 stays a 0R
   0402 hand-fit footprint (Cheapest fitted, Safer DNP) — the only
   implementation that keeps Safer's Q1+R1 meaningful. Never fit both
   LINK1 and Q1.
8. **PCBA fee basis corrected.** The v4.3 model charged a $3.07
   "Extended fee" per extended part. That $3.07 is the **Economic**
   rate; Standard PCBA charges **$1.53 per unique part (Basic or
   Extended)** with no separate extended fee (verifier relay). The v4.4
   model uses $1.53/unique only, and v4.3 is restated on the same basis
   for the delta (see "Cost reconciliation").
9. **Small-value prices re-based to live LCSC tiers.** The v4.3
   BOM_priced.csv prices are not reproducible from LCSC today (C1525
   $0.0017 is below LCSC's lowest tier; C15195 $0.0023 and C2286 $0.0036
   equal only the @100k tiers). v4.4 uses live @100 tiers: C1525
   $0.0035, C15195 $0.0044, C2286 $0.0078, C19702 $0.0085 (@200 tier,
   no @100 tier exists), C26083 $0.0011, C25741 $0.0013. Expensive parts
   in v4.3 do match LCSC (@30 tiers) and are kept.
10. **ENIG surcharge ($20/$30 per order) is an ESTIMATE** (brief §4).
    Confirm it in the JLC quote. It is applied inside the JLC goods
    value (so duty applies), which reproduces the brief's delta math
    ($20 × 1.4396 × 93 / 100 = ₹26.8; $30 × 1.4396 × 93 / 200 =
    ₹20.1 — v4.5, B7, FX ₹93 dated 28 Nov 2026).
11. **U1/U2 are Standard Only because of U1/U2 specifically.** U1
    PB-03F (C2980027) and U2 LIS2DW12TR (C189624) are confirmed
    "Standard Only" on JLCPCB (per-part flag). The reed C315909 and
    supervisor C96333 are Extended yet listed "Economic and Standard".
    Standard PCBA is required regardless. LIS2DW12 page notes **MSL 3,
    X-ray inspection required** — flag to the assembler.
12. **TPS3839 (C96333) stock is thin: 370 units on LCSC** (30 Nov 2026)
    — covers a 200-board Safer run with only 170 spare. Re-check JLCPCB
    assembly stock at order time before committing to 200× Safer.
13. **LINK1 0R LCSC number: not independently tested** (out of the
    verifier's scope); the brief's "no number found" stands as-is.
14. **v4.3 corrections 1–6 and 9 carry over unchanged** (C7 = C15195,
    C3–C5/C6 = C1525, both Basic; 3 fitted extended unique parts
    Cheapest / 4 Safer; Economic PCBA not orderable; LP1 currents from
    LIS2DW12 Table 10 with LOW_NOISE=0; temp sensor ±15 °C, die
    temperature, trend-only; case 25.4 g, ₹210 both variants).
15. **v4.3 correction 7 ("guard blindness") is ADDRESSED in v4.4** by
    the new guard thresholds (§3.3), C8, and chunked flash writes — but
    the guard still samples the resting voltage, so T7 bench remains the
    evidence for real behaviour. See "Open risks".
16. **v4.3 correction 8 (the 2.965 V dip) stays withdrawn.** Grok's
    SPICE 2.965 V checks out against the v4.3 simulation (2.961 V);
    the "3 V drop" challenge was wrong (it ignored the decoupling caps).

## What changed vs v4.3 (simulation fixes)

### Added
- **C8 47 µF 0805, LCSC C16780** (same part as C1, Samsung
  CL21A476MQYNNNE), VDD → GND beside C1 at (14.5, 21.5), as close to U1
  pin 8 (VDD) / pin 15 (GND) as the layout allows. Total VDD bulk =
  C1 47 + C2 10 + C8 47 = **104 µF nominal**. C8 pad 2 (GND) has **2
  GND vias** (preroute: (16.2, 21.5) and (15.45, 23.0)). The second
  47 µF cuts the 300 Ω cold-cell advert dip from 0.33 → 0.19 V nominal
  (0.59 → 0.34 V derated) per the v4.3 simulation.
- **Q3 2N7002 SOT-23, LCSC C8545** (Basic, verified) + **R15 1k 0402,
  LCSC C11702** (same part as R4). Q3 pin 1 (G) → /Q2_G, pin 2 (S) →
  GND, pin 3 (D) → new net **/VDD_BLEED**; R15: /VDD → /VDD_BLEED.
  With the reed open, R9 holds /Q2_G at 0 V, Q3 is OFF and Q3/R15 add
  **0 µA**. With the reed closed (magnet), /Q2_G is at VBAT_RAW, Q2
  turns OFF (cell isolated) and Q3 turns ON, discharging VDD through
  R15 — VDD reaches below UVLO 1.63 V in ~46 ms (sim), so a 0.5 s
  magnet swipe now resets cleanly instead of needing ~26 s. Cell draw
  while the magnet is held stays 3.6 µA (R9 only). Placement: Q3
  (29.0, 5.5), R15 (27.3, 8.5), top side — the only top-side spot that
  clears the U1 courtyard, the H2 mounting-hole courtyard (r 2.45),
  the Q2/LINK1/Q1 courtyards and the U1 right-edge pads. Tightest
  clearance is Q3's gate/source pads to U1 pins 21/20: **0.36 mm,
  2.4× the 0.15 mm DRC rule** (DRC passes with 0 violations); the H2
  courtyard margin is 0.39 mm (true polygon — the earlier 0.05 mm was
  a bounding-box-corner estimate). Q3 was (28.7, 5.5) at v4.4 release
  with 0.15 mm clearance, exactly at the rule; fix round v4.4-fw-3
  (2 Dec 2026) moved it +0.3 mm east. See STATUS for the placement analysis.
  Bottom side was not used (it would need a two-sided assembly quote
  JLC has not given).

### Changed
- **PCB finish: ENIG (1 U")** — the v4.3 job file said "None". The
  Gerber job file now says `"Finish": "ENIG"` (set in `export.sh` —
  kicad-cli writes "None" and there is no finish setting in board
  setup), and `mfg/JOB_NOTE_JLCPCB.txt` states ENIG explicitly. The
  2 × 2 mm LGA-12 and the PB-03F castellations need a flat finish.
- **Firmware battery guard (§3.3):** thresholds 3.30 V (low-battery
  flag, no flash writes) / 3.05 V (radio off, re-check every 60 s,
  resume above 3.10 V); sleep (not busy-wait) during the 45 ms settle
  (+≈0.1 µA, not +13.5 µA); flash writes split into ≤2 ms chunks with
  ≥50 ms sleep; ignore VBAT samples within 50 ms after TX.
- **Accelerometer (§3.2):** continuous 12.5 Hz sampling, never gated
  on INT1/the sleep state; legal register values at 12.5 Hz
  (WAKE_UP_DUR SLEEP_DUR = 1 → (16+512)/ODR = 42.24 s; SLEEP_ON is
  0 so the sleep duration does nothing — the sleep-duration claim
  is dropped, v4.5 B1).
- **Payload (§3.4):** byte 7 activity in 4 mg steps; byte 8
  temperature trend-only (±15 °C offset).

### Kept
- **LINK1 as a 0R 0402 hand-fit footprint** (see correction 7 — the
  copper bridge was not used). **C7 = C15195, C3–C5 (C6 DNP) =
  C1525** — not reverted to C1524/C60474 (Extended). **(v4.5, B4):**
  C1525 re-checked live 2026-12-03 — JLCPCB part page:
  CL05B104KO5NNNC, Basic, PCBA Type "Economic and Standard",
  Availability: **InStock**, from $0.0021; corroborated by
  third-party snapshots (tscircuit 2026-11-07 official JLC API:
  26,574,876 in stock, can_purchase true, is_basic true;
  cartercole 2026-11-13: 31,892,084). C1525 stays the design part;
  Yageo C60474 stays the drop-in fallback (Extended) if C1525 ever
  goes out of stock. Re-check at order time (stock changes daily).
- Pin map UNCHANGED from v4.3. Board stays **36 × 30 mm**, 2-layer,
  1.0 mm FR-4, 4 × M2 holes, PB-03F antenna overhang 5 mm + keep-out.
- Case UNCHANGED (see "Case" below).

## GPIO assignment (PB-03F, U1 — datasheet Table 6)
| Signal | Pin | U1 pin | Notes |
|---|---|---|---|
| P0 | P0 | 12 | **NC** (was PIEZO_OUT in v4.1) |
| P34 | P34 | 13 | **NC (Cheapest) / SUP_OUT (Safer)** — U6 RESET, active-low, push-pull; LOW = VDD below 2.93 V nominal (2.857–2.974 V). DNP footprint only in Cheapest. |
| P15 | P15 | 1 | **NC** (was NTC_SENSE in v4.1) |
| P31 | P31 | 3 | **VBAT_EN — drives R14 only** (was shared NTC_EN in v4.1). LOW = sample VBAT, high-Z idle. There is no NTC any more. |
| P23 | P23 | 19 | VBAT_ADC + C7 10 nF to GND |
| P18 | P18 | 11 | LED (D1 + R4) |
| P33 | P33 | 6 | **NC** (was LED_G in v4.1) |
| P20 | P20 | 18 | **NC** (was LED_B in v4.1) |
| P7 | P7 | 4 | ACC_INT1: wake-up/activity |
| P24 | P24 | 20 | ACC_INT2: FIFO watermark |
| P11 / P14 | P11 / P14 | 2 / 7 | SCL / SDA (bit-banged I2C), R2/R3 10k pull-ups, unchanged |
| P32 | P32 | 5 | TAMPER (R8/C6 DNP) |
| P16 / P17 | P16 / P17 | 9 / 10 | NC (crystal pins) — left unconnected; internal-RC assumption **UNCONFIRMED** (bench check, see below) |
| SWDIO / SWCLK | P2 / P3 | 16 / 17 | Unchanged |
| UART RX / TX | P10 / P9 | 21 / 22 | Unchanged |

## Firmware register settings (brief §2 — to be implemented, not yet written)
- **Accelerometer (LIS2DW12):** Low-Power Mode 1, ±2 g, ODR **12.5 Hz
  default** (25 Hz is a build flag). **LOW_NOISE=0** (else the 25 Hz
  current is 2.0 µA, not 1.5 µA — v4.3 correction 5). **Sample
  continuously**: FIFO watermark on INT2 → burst read → features →
  classification on every 10 s window. **Never gate FIFO reads or
  classification on INT1 / the sleep state.** INT1 is a motion/"alive"
  flag and the optional storage wake only.
- **Register table (legal at 12.5 Hz, bench-verify against DS11811):**

| Register | Addr | Value | Meaning |
|---|---|---|---|
| CTRL1 | 20h | **0x20** | ODR 0010 = 12.5 Hz, MODE 00 Low-Power, LP_MODE 00 = LP1 (25 Hz flag: 0x30) |
| CTRL6 | 25h | **0x00** | ±2 g, BW ODR/2, FDS 0, **LOW_NOISE 0** |
| CTRL4_INT1_PAD_CTRL | 23h | **0x20** | INT1_WU (wake-up on INT1 → P7) |
| CTRL5_INT2_PAD_CTRL | 24h | **0x02** | INT2_FTH (FIFO threshold on INT2 → P24) |
| FIFO_CTRL | 2Eh | **0xDF** | continuous mode (110), FTH = 31 |
| WAKE_UP_THS | 34h | **0x02** | WK_THS = 2 → **62.5 mg** (1 LSB = FS/64 = 31.25 mg), SLEEP_ON 0. Storage mode: 0x42 |
| WAKE_UP_DUR | 35h | **0x01** | WAKE_DUR 0 (1 sample), **SLEEP_DUR = 1 → (16+512)/ODR = 42.24 s** at 12.5 Hz (DS11811 Rev 8 Table 71: default 0000 = 16/ODR, 1 LSB = 512/ODR; the old "40.96 s" omitted the 16/ODR base). **SLEEP_ON is 0, so the sleep duration does nothing — the sleep-duration claim is dropped (v4.5, B1)** |
| CTRL7 | 3Fh | **0x20** | INTERRUPTS_ENABLE |

  SLEEP_DUR steps (DS11811 Rev 8 Table 71): SLEEP_DUR=n is
  (16+512n)/ODR — 0 → 16/ODR = 1.28 s; 1 LSB = 512/ODR, so
  SLEEP_DUR=1 at 12.5 Hz is 42.24 s (the old "40.96 s" omitted the
  16/ODR base). **SLEEP_ON is 0, so the sleep duration does
  nothing and the sleep-duration claim is dropped (v4.5, B1).**
  On the v4.3
  sim: 62.5 mg / 41 s gives 14.9 wakes/h, 81% awake duty and 0 false
  wakes in 10 min still. Bench-tune with T5. If anything is ever gated,
  use 31 mg / SLEEP_DUR 2 (83.2 s), which missed 0% of rumination bouts.
- **0.5 s power-up blank:** ignore INT1 for 500 ms after POR / reed
  reset, then read WAKE_UP_SRC (38h) and ALL_INT_SRC (3Bh) to clear.
  After every reset, soft-reset the LIS2DW12 (CTRL2 bit 6 SOFT_RESET)
  before configuring it.
- **Temperature:** read LIS2DW12 OUT_T **0x26 (8-bit, 1 °C/LSB,
  0 LSB = 25 °C)** once a minute. Coarse/trend-only or calibrate
  per unit (v4.3 correction 6). **(v4.5, B8): 0x26 is the one
  temperature source** — the old "0Dh/0Eh, 12-bit" was a different
  register pair (OUT_T_L/OUT_T_H), not the temperature output;
  datasheet §8.10 documents OUT_T as THE temperature output.
- **Brown-out guard (§3.3, v4.4):** set P31 (VBAT_EN) LOW, **sleep**
  (not busy-wait) for **45 ms** with P31 held LOW in GPIO retention,
  wake, read P23 in the **ADC attenuated/AUTO range** (VBAT_ADC is
  1.5–1.8 V and idles at VDD), then set P31 high-Z. Calibrate once per
  unit at 3.30 V on the bench (divider ±0.5% = ±18 mV, plus ADC gain
  error) and store the offset. Thresholds (on the resting reading,
  after ≥50 ms with no TX or flash activity):
  - **≥ 3.30 V:** normal. Flash writes allowed.
  - **< 3.30 V:** set the low-battery flag in the payload. **No flash
    writes.**
  - **< 3.05 V:** **radio off**, deep sleep, re-check every **60 s**
    (not hourly), resume above 3.10 V (50 mV hysteresis).
  Flash writes (only at ≥3.30 V): split into **≤2 ms chunks** with
  **≥50 ms sleep** between chunks, so each chunk dips no more than an
  advert. Write rarely (config and counters only, not a data log).
  Ignore any VBAT sample taken within 50 ms after TX. Safer: a SUP_OUT
  LOW within 50 ms of a TX is a battery-health flag, not a reset.
  This addresses v4.3 correction 7 ("guard blindness"): the guard still
  samples resting voltage, but the thresholds now act on the sag the
  simulation found (cold cell dips to 2.66 V at 3.0 V/300 Ω with
  57 µF; 2nd 47 µF cuts the dip 0.34→0.20 V; flash write 2.19 V at
  57 µF — parent-verified), C8 shrinks the dip, and chunked writes
  keep any single dip at advert size. T7 bench is still the evidence.
- **Other:** 0.5 s power-up wake blank (S2) — ignore all wake/interrupt
  sources for the first 500 ms after power-on or reed power-cycle, then
  clear the LIS2DW12 interrupt sources. Classification (S4) and payload
  (S5) as below. Burst FIFO reads (S6): one burst at the fastest
  reliable bit-bang rate (target ≥400 kHz effective). Adverts every 10 s
  by default (2 s as an option). Single LED blink ≤2 ms.
- **VBAT sampling note (v4.3):** R13 top is on VDD (carried from v4.1),
  so the divider reads VDD/2 — the same value while Q2 is on
  (VDD ≈ VBAT_RAW). P31 now drives R14 only (no NTC). A firmware bug
  that leaves P31 LOW would draw 1.8 µA continuously through R13/R14;
  verify the switching sequence on a prototype with a current meter.
  With the reed held closed (power-cycle), P23 must read 0 V — if it
  reads anything above 0, a back-power path remains. **Reed bleed
  (v4.4):** with the reed held, Q3 discharges VDD through R15 in
  ~46 ms (sim, 45 ms with 2N7002 + 1 kΩ; no-bleed ~26 s from 3.0 V —
  parent-verified). Cell current with the magnet held ≤4 µA (T4).

## Payload format (brief §2.3 — 12 bytes per minute, repeated in every advert during the following minute)
| Byte(s) | Field | Format |
|---|---|---|
| 0 | eat seconds | 1 B |
| 1 | rumination seconds | 1 B |
| 2 | rest seconds | 1 B |
| 3 | walk seconds | 1 B |
| 4–6 | posture X/Y/Z | 3 B, int8 ×0.01 g |
| 7 | activity | 1 B, **mean VeDBA in 4 mg steps** (0–1,020 mg, saturate at 255). Was 2 mg (it clipped 4.1% of windows; p99 937 mg). |
| 8 | temperature | 1 B, °C int8, LIS2DW12 OUT_T (12-bit, 16 LSB/°C, 0 = 25 °C). **Trend only** — die temperature with an uncalibrated offset of up to ±15 °C (datasheet); don't use it for alarms or absolute °C without a per-unit calibration. |
| 9 | battery | 1 B, 10 mV steps above 2.5 V |
| 10–11 | sequence | 2 B |
Total 12 bytes — fits a legacy advert. Classification (S4): a small
decision-tree/forest on 10 s windows (posture means, VeDBA, ODBA,
jaw-band 0.8–1.5 Hz fraction, >3 Hz fraction, dominant frequency),
accumulating seconds per behaviour per minute: eating, ruminating,
resting, walking. Cow-data test (brief S3): rumination recall 84.9% at
12.5 Hz vs 82.7% at 25 Hz (87.0% at full rate) — 12.5 Hz is the default.
Classifier at 12.5 Hz, 10-tree depth-6 forest: 86% overall, 87%
rumination recall (v4.3 sim). Wake gating cuts rumination recall from
87% to 29% — which is why classification is never gated on INT1.

## Board
**36 × 30 mm**, 2 layers, 1.0 mm FR-4, rounded corners r2, 4 × M2 holes at
(3,3), (33,3), (3,27), (33,27). GND pour both layers (notched around the
antenna keep-out) + stitching vias. U1 Ai-Thinker PB-03F (PHY6252) at
(18,7), antenna end overhanging the board by 5 mm per datasheet §7.2
scheme 1; antenna keep-out on both layers (rule areas + GND-pour notch,
x 9.5–26.5, y 0–4.5). ER14505 wired cell on J1 pads (hand-soldered,
potted — no battery hatch, no coin-cell holder). J2 tamper-loop pads DNP.
**Pod interior must clear the 5 mm module overhang** (see `cad/FIT_REPORT.md`).
**Frozen for the enclosure agent:** board outline, 4× M2 holes, U1
position / orientation, J1 position, J2 tamper pads — none moved after the
case was fitted to this board. New in v4.4: C8 (14.5, 21.5), Q3 (29.0,
5.5), R15 (27.3, 8.5) — all top side, all inside the 36 × 30 mm outline.

## Case (2-part, brief §5 + §6.4 — UNCHANGED from v4.3)
- **CASE VERDICT: CASE NOT NEEDED.** The v4.3 case fits the v4.4 board
  with every new-part clearance ≥0.5 mm (measured — see
  `cad/FIT_REPORT.md`): tightest is Q3 to the lid plug rim inner edge,
  **5.25 mm**; C8 to the rim bottom is 6.75 mm; R15 to the rim is
  7.90 mm; nearest lid screw is 18.7 mm from Q3. No new part sits under
  a lid boss or under the plug rim. LED alignment, cell bay and the 4×
  M2 holes are unchanged (D1, J1, holes unmoved).
- **Parts:** base with a sealed cell bay + lid ONLY. No hatch, no printed
  buckles, no breakaway link, no extra screws (**4 × M2 self-tappers**).
- **Material:** UV-stable ASA FDM. One lid gasket (1 mm silicone or
  printed TPU) + vent.
- **Outer size 58 × 68 mm** (not the planned 54 — the 54-wide cell bay
  needs 2 mm end walls, so the outer must be ≥58). Board cavity 39 × 38,
  cell bay 54 × 16.5 for the ER14505 (50.5 × Ø14.5 mm).
- **Fit (from `cad/fit.json`, `cad/FIT_REPORT.md`):** no clearance below
  0.5 mm. Tightest overall is the module overhang clearance, 0.9 mm —
  do not shrink the cavity north wall. Board clearances W/E 1.5 mm,
  S 1.5 mm, N 6.5 mm; cell-bay end 1.75 mm, radial 1.0 mm; lid-to-cell-top
  2.5 mm; lid-to-board-top 8.9 mm; cell→J1 wire 44.6 mm.
- **Mass at 30% infill (estimate, 0.45× solid, ASA 1.07 g/cm³):** base
  19.3 g, lid 5.7 g, gasket ~0.3 g (solid silicone/TPU), LED lens ~0.1 g
  (solid clear PC) → **total ~25.4 g**. Weigh the first print — the
  infill factor is slicer-dependent.
- **Strap:** bought 38 mm webbing + POM side-release buckle (NOT
  printed) — the buckle doubles as the breakaway link (target ~25 kg,
  to be measured in T7). Do not model a printed buckle.
- **LED window:** 5×3 mm slot over D1 with a clear-PC light-pipe insert
  (4.8×2.8 mm) — an optical insert, NOT a third structural part
  ("2-part" = base + lid).
- **Vent:** Ø2.0 hole + Ø8.0 membrane seat at (0,−6.5), over the cavity
  inside the gasket ring.
- **Files:** `cad/base.step/.stl`, `cad/lid.step/.stl`, `cad/gasket.step/.stl`,
  `cad/led_lens.step/.stl`, `cad/pod_assembly.step`, `cad/fit.json`,
  `cad/FIT_REPORT.md`, `cad/cad.py` (CadQuery 2.8.0 generator). The STEP/STL
  files are the v4.3 case, copied unchanged; the lid text still reads
  "SMART COLLAR v4.3" deliberately (a style change, not a fit change).
- **Open case items:** IP67 untested (gasket + vent membrane
  unvalidated — T6); breakaway force to be measured on the bought buckle,
  not assumed (T7); LED lens is a clear-PC insert, print/buy separately
  from the ASA parts.

## Files
- `kicad/` — full KiCad project (`cow_collar_v4.kicad_pro/.kicad_sch/.kicad_pcb`,
  `cow_collar_v4.kicad_sym`, `sym-lib-table`, `fp-lib-table`,
  `cow_collar_v4.pretty/PB-03F.kicad_mod`, `Reed_59170.kicad_mod`)
  (TLV3691_DPF and J5_PIEZO footprints deleted with the piezo path.)
- `mfg/BOM_JLCPCB.csv`, `mfg/CPL_JLCPCB.csv` — JLCPCB SMT assembly, top
  side only, **Cheapest variant**. U1 (PB-03F) is IN the JLC BOM
  (Standard PCBA — it is "Standard Only" on JLCPCB). J1 (ER14505) and
  LINK1 (0R jumper, no verified LCSC number) are hand-fit / consigned.
  Q1 is NOT in the Cheapest JLC BOM (DNP in Cheapest — only Q2 is
  fitted). The Cheapest JLC BOM covers 20 SMT parts as 13 CSV rows
  (C1/C8 share one row, C3/C4/C5 share one, R2/R3 share one, R4/R15
  share one, R9/R13/R14 share one).
- `mfg/BOM_JLCPCB_Safer.csv`, `mfg/CPL_JLCPCB_Safer.csv` — the same,
  **Safer variant** (U6, Q1, R1, C6, R8 fitted; LINK1 DNP). 25 SMT parts
  as 15 CSV rows. Safer CPL positions for the five Safer-DNP footprints
  come from `scripts/design.py` (gen_pcb.py marks DNP footprints
  excluded-from-pos, so no kicad-cli pos export lists them).
- `mfg/BOM_full.csv` — every part, one row per designator, incl. hand-fit
  and DNP options, with the per-designator MPN from `design.py` (the
  grouped bom_raw.csv concatenates different MPN notes for C3–C6,
  Q1/Q2 and R8/R9/R13/R14 — the full BOM does not).
- `mfg/BOM_priced.csv` — per-collar ₹ totals, reconciled below.
- `mfg/JOB_NOTE_JLCPCB.txt` — paste into the JLCPCB order notes:
  **ENIG finish**, Standard PCBA, top side only, preview checks.
- `mfg/cow_collar_v4_schematic.pdf`, `mfg/cow_collar_v4_pcb.step`,
  `mfg/cow_collar_v4_pcb.glb`
- `mfg/cow_collar_v4_JLCPCB_gerbers.zip` — all layers + PTH/NPTH drill +
  maps + job file (14 files, verified by listing; job file Finish =
  ENIG)
- `mfg/gerbers/` — the individual Gerber/drill files the zip was made from
- `mfg/ERC_report.txt`, `mfg/DRC_report.txt`
- `mfg/pos_raw.csv` (Cheapest, DNP excluded), `mfg/pos_all.csv` (all
  footprints incl. DNP, for the Safer CPL)
- `images/` — `pcb_2d_top/bottom.png` (+ `.pdf` sources, 2D plots) and
  `pcb_3d_top/bottom.png` (isometric renders of the STEP — see
  `scripts/render_3d.py`; U1/SW1 appear as empty pads, no 3D model)
- `POWER_BUDGET.md` — sleep, sampling, FIFO read, classification, adverts;
  every number marked measured / datasheet / estimate. v4.4: Q3/R15 add
  0 µA (reed open); the guard sleeps during the 45 ms settle (+≈0.1 µA).
- `scripts/` — generators (`design.py` = single source of truth,
  `gen_pb03f_fp.py`, `gen_reed_fp.py`, `gen_sch.py`, `gen_pcb.py`,
  `zones.py`, `preroute.py`, `fixup.py`, `stitch.py`, `jlc_files.py`,
  `bom_priced.py`, `render_3d.py`, `build_all.sh` = full build,
  `export.sh` = full export). `probe.py` / `probe2.py` / `probe3.py` are
  read-only DRC-diagnosis probes from the v4.3 build — not part of the
  deliverable pack, kept for the next rebuild.
- `tools/` — Freerouting 2.6.0 jar + bundled Temurin JRE 25 (copied from
  v4.1; v4.1 untouched)
- `cad/` — case generator + STEP/STL + fit report (see "Case")
- `research/` — PB-03F, LIS2DW12, TPS3839 datasheets (carried from v4.1;
  TLV3691 / 7BB-20-6C / NCU15 datasheets are no longer used — the parts
  are removed)

## Cost reconciliation (recomputed, Standard PCBA both variants)
From `scripts/bom_priced.py` (`mfg/BOM_priced.csv`), **₹93/USD dated
28 Nov 2026 (v4.5, B7 — one FX rate; the v4.4 files used undated
₹92.3)**, duty
43.96% on the JLC goods value (brief §5 figure, **UNVERIFIED**), bare PCB
$55/order EST, DHL $35/order EST, PCBA fixed fees EST (JLC Standard fee
schedule as used in the v4.3 cost model, not re-verified against a live
JLC quote), **ENIG surcharge $20/order @30 / $30/order @200 EST**
(brief §4 — confirm in the JLC quote).

| | Cheapest @30 | Cheapest @200 | Safer @30 | Safer @200 |
|---|---|---|---|---|
| Parts $/board | $2.3640 | $2.0743 | $3.0778 | $2.7192 |
| Unique LCSC parts (fitted) | 13 | 13 | 15 | 15 |
| Extended unique parts | 3 (U1, U2, SW1) | 3 | 4 (+U6) | 4 |
| PCBA fixed $/order | $53.66 | $53.66 | $56.72 | $56.72 |
| JLC landed $/order | $322.32 | $831.85 | $357.55 | $1,021.93 |
| JLC ₹/board | ₹999 | ₹387 | ₹1,108 | ₹475 |
| Case ₹210 + cell + strap ₹102 + gasket/vent/screws + fit/test + LINK1 (Cheapest only ₹1) | ₹525 | ₹525 | ₹630 | ₹630 |
| **Total per collar v4.5** | **₹1,524** | **₹912** | **₹1,738** | **₹1,105** |
| v4.3 RESTATED (same corrected basis) | ₹1,420 | ₹883 | ₹1,635 | ₹1,076 |
| **Delta v4.5 − v4.3 restated** | **+₹104** | **+₹29** | **+₹104** | **+₹29** |
| v4.3 as published (old basis, for reference) | ₹1,452 | ₹884 | ₹1,679 | ₹1,075 |

Non-JLC detail: Cheapest = case ₹210 + cell ₹133 (IndiaMART) + strap
₹102 + gasket/vent/screws ₹54 + fit/test ₹25 + LINK1 ₹1 = ₹525. Safer =
case ₹210 + cell ₹219 (branded) + strap ₹102 + gasket/vent/screws ₹59 +
fit/test ₹40 = ₹630. (The brief's per-variant cell/gasket/fit values are
kept; all are UNVERIFIED estimates — see below.)

- **The ₹1,000 target at 200 units: Cheapest @200 is ₹912 — met. Safer
  @200 is ₹1,105 — over it by ₹105.** (v4.3: Cheapest ₹884 met, Safer
  ₹1,075 over by ₹75 — both moved up by the v4.4 delta and the
  live-price re-basing, partly offset by the corrected fee basis.)
- **What changed vs v4.3 (two layers — keep them separate):**
  (a) **Basis corrections** (not v4.4 changes): live LCSC tiers replace
  the v4.3 secondary-source estimates (+≈₹2/collar on small parts), and
  the $3.07 Extended fee is removed from Standard PCBA (−₹41/collar
  @30 Cheapest, −₹54 @30 Safer, −₹6/−₹8 @200). Net effect on the
  restated v4.3 baseline: Cheapest ₹1,452→₹1,420 @30, ₹884→₹883 @200;
  Safer ₹1,679→₹1,635 @30, ₹1,075→₹1,076 @200. (v4.5: the restated
  baseline also moves with the FX ₹93 rate — the @30 figures above
  are the ₹93 values; the v4.4 ₹92.3 restated baseline was
  ₹1,414/₹880/₹1,627/₹1,073.)
  (b) **True v4.4 delta** (new parts + feeder + ENIG): parts +$0.0582/
  board (≈₹7.8/collar: C8 $0.0419 + Q3 $0.0153 + R15 $0.0010) +
  1 feeder slot $1.53/order (₹6.8 @30, ₹1.0 @200) + ENIG ($20/order
  ₹89.3 @30, $30/order ₹20.1 @200) = **+₹104 @30, +₹29 @200** for
  both variants. ENIG dominates the @30 delta.
- **Hand-check:** the script totals were recomputed by hand from the
  CSVs (3 Dec 2026, v4.5, FX ₹93) and agree exactly (Cheapest
  ₹1,524.2 → ₹1,524 / ₹911.8 → ₹912; Safer ₹1,738.4 → ₹1,738 /
  ₹1,105.2 → ₹1,105; restated v4.3 ₹1,420.3/₹882.9/₹1,634.5/
  ₹1,076.3 → ₹1,420/₹883/₹1,635/₹1,076). Parts subtotals, fixed
  fees, goods, landed and
  per-collar figures were all checked line by line.
- **Grok's §4 totals are not reused** (correction 5): Grok's v4.4
  Cheapest ₹1,128 @200 sits ₹216 above our recomputed ₹912, because
  Grok's v4.3 baseline (₹1,091 @200) already sat ₹208 above our
  restated v4.3 (₹883 @200) — the brief's prices and fee basis differ
  from the live tiers and the corrected Standard fees.
- **Unverified lines (carried from brief §5, not re-checked):** cell
  ₹133 / ₹219, strap ₹102, gasket/vent/screws ₹54 / ₹59 EST, fit cell +
  flash + test ₹25 / ₹40 EST, duty 43.96%, bare PCB $55/order EST, DHL
  $35/order EST, PCBA fixed fees EST, **ENIG $20/$30/order EST**.
  **Re-check all of these at order time; they move the totals more than
  the PCBA fees do.**
- @200 uses the @100 LCSC tier as a conservative proxy (the @200 tier
  would be lower). Q3 uses the @50 tier ($0.0153) for both quantities
  (no @100 tier exists; @500 is $0.0116). C19702 uses the @200 tier
  ($0.0085) for both quantities (no @100 tier exists).

## Things to verify before ordering (not tested)
1. **Footprints are UNVERIFIED vs physical parts** — PB-03F, reed
   `Reed_59170` (derived from the Littelfuse datasheet drawing, NOT
   against a physical part), LGA-12, SOT-23 (Q3 2N7002: pinout 1=G 2=S
   3=D verified against Vishay/ON Semi/NXP/Diodes Inc. datasheets, but
   the JSCJ PDF itself could not be text-fetched — confirm the JSCJ
   drawing before ordering), and the 0402/0603/0805 lands. Print 1:1,
   lay the real parts on them, check pin 1 orientation on each before
   ordering. (T1.)
2. In the JLCPCB preview check rotation/polarity of U2 (LGA-12 pin 1),
   Q2/Q3 (SOT-23), D1 (cathode = pad 1), and the PB-03F orientation
   (antenna end up, overhanging). CPL rotations are in
   `mfg/CPL_JLCPCB.csv` / `mfg/CPL_JLCPCB_Safer.csv` — verify them
   against the JLC preview, do not trust them blindly. Q3 rotation 0,
   C8 rotation 0, R15 rotation 0 in both CPLs.
3. Stock at order time: PB-03F (C2980027), U2 (C189624), reed (C315909),
   U6 (C96333, Safer only — **only 370 units on LCSC 30 Nov 2026**,
   re-check before committing to 200× Safer). Re-check the LCSC tier
   for the reed at 200. **LINK1 has no verified LCSC number** — either
   find a 0R 0402 jumper in the JLCPCB library at order time or hand-fit
   a wire link (see "What changed" above). **ENIG surcharge: confirm the
   $20/$30 per order in the JLC quote** (it is an estimate in this pack).
4. RF: no antenna tuning or range test has been done. Field-test Coded
   PHY range with 5 boards before ordering 30 (T8). Module sleep
   current (1 vs 50.58 µA, carried from v4.1) is unresolved — measure
   on the prototypes (T2).
5. Enclosure: IP67 not tested (T6). Breakaway force not measured (T7).
6. Mechanical: the module overhangs the top board edge by 5 mm — check
   the pod interior clears it (the case was fitted to this board; the
   clearance is 0.9 mm, the tightest in the fit report — do not shrink
   the cavity north wall).
7. **Brown-out guard bench check (v4.4):** T3 — bench supply with a
   **300 Ω series resistor** (simulates a cold/old ER14505), ramp 3.6 →
   2.5 V, 10 mA / 2 ms TX + flash chunks. VDD never < 2.7 V while the
   radio is on; low-battery flag below 3.30 V; no flash write below
   3.30 V; radio off below 3.05 V; resumes above 3.10 V; 0 flash
   corruptions over 100 cycles. Also a real ER14505 at 0 °C (fridge)
   if possible. In Cheapest there is no hardware supervisor to catch a
   guard bug.
8. **P16/P17 are the 32.768 kHz crystal pins, left unconnected — confirm
   the module runs without an external 32 kHz crystal** (internal-RC
   assumption still UNCONFIRMED). If the module does not start or its
   sleep timer is wrong, this is the first suspect.
9. **P31 drives R14 only now** — confirm in firmware that VBAT_EN is
   driven LOW to sample and high-Z idle, and that no code still drives
   P31 HIGH expecting an NTC (there is no NTC any more).
10. **DW12 driver must be written/validated** (carried from v2.1).
    Registers differ from the DH12; the firmware change is outside this
    pack — do not order boards for a firmware build that still assumes
    DH12 registers. The v4.4 register table (§3.2) is the target.
11. **Reed actuation distance is a bench check, not a datasheet
    guarantee** (carried from v2.1). The 10–15 AT operate range is for a
    bare switch; actuation through the potting compound + pod wall must
    be tested with the actual magnet on a potted prototype.
12. **TAMPER on P32 / LED_R on P18 (v4.1 moves, unchanged in v4.4):**
    confirm in firmware that TAMPER is read on P32 (not P16) and the red
    LED is driven on P18 (not P32).
13. **KiCad version:** this pack was built with **KiCad 9.0.9**. A VM
    restart on 30 Nov 2026 wiped KiCad back to the system 7.0.11 and
    purged the cached 9.0.9 .debs; 9.0.9 was reinstalled from the
    Launchpad PPA pool (debs verified against the PPA Packages index).
    The same wipe recurred on 1 Dec 2026 and 9.0.9 was reinstalled from
    the saved debs. **The four 9.0.9 .debs are saved persistently at
    `~/workspace/kicad-9.0.9-debs/`** — if a future restart reverts KiCad
    again, reinstall from there (`sudo dpkg -i` the four debs), do not
    rebuild with 7.0.11 (the project uses 9.0 features).

## Acceptance tests (§8) — what ran, what needs the bench
**None of T1–T9 was run.** There is no assembled board, no cell, no
case print and no bench in this task, so no bench result is claimed.
What was done instead: the simulation fixes the tests guard (S1 ADC
cap, S2 power-up blank, S3 ODR choice, S4 classification, S6 bus
speed) were validated in simulation / on cow data per the brief — those
sims are not re-run here and are not T1–T9 results.

| Test | Pass criteria | What it needs |
|---|---|---|
| T1 Footprint 1:1 print | PB-03F, LIS2DW12, reed, the 0805s and SOT-23s match the printed pads | Real parts + 1:1 print from `images/pcb_2d_top.pdf`. |
| T2 Bench sleep current (PPK2) | Sleep, no advert: ≤10 µA. Average at 12.5 Hz with 10 s adverts: ≤35 µA. Report the PHY6252 deep-sleep current, the FIFO burst time and current, and the guard wake time | Assembled board + PPK2/µCurrent. |
| T3 Cold-cell brown-out | Bench supply with a **300 Ω series resistor**, ramp 3.6 → 2.5 V, 10 mA / 2 ms TX + flash chunks. VDD never < 2.7 V while the radio is on; low-battery flag below 3.30 V; no flash write below 3.30 V; radio off below 3.05 V; resumes above 3.10 V; 0 flash corruptions over 100 cycles. Also a real ER14505 at 0 °C (fridge) if possible | Assembled board + bench supply. |
| T4 Magnet reset time | Magnet on the reed for 0.5 s, 2 s and 10 s: VDD < 1.6 V within **≤100 ms** (scope), clean boot on release, **20/20** resets. Cell current with the magnet held ≤4 µA. With the reed open, Q3/R15 add 0 µA (T2 unchanged) | Assembled board + scope + magnet. |
| T5 Wake | **(v4.5, B1 — rewritten, option (b)):** shake / tilt the board to fill the FIFO past the watermark (FTH 31); confirm the collar wakes on INT2 (P24), burst reads, and classifies; every watermark wake produces a FIFO burst read and a classified window; no window is lost when the collar is shaken continuously for a minute. Classification runs continuously whatever the INT1 state (log windows during "sleep"). **The sleep-duration claim is DROPPED: there is no SLEEP_DUR readback to test** (SLEEP_DUR=1 is 42.24 s at 12.5 Hz, but SLEEP_ON is 0 so the duration does nothing). The old T5 row (INT1 wake within ≤100 ms + "SLEEP_DUR reads back 1 (≈41 s)") is deleted — INT1 is no longer a wake source (fix #8) and the 40.96 s figure was wrong | Assembled board + shake/tilt stimulus. |
| T6 IP67 soak | 1 m water, 30 min, sealed pod with a cell; no ingress (tissue/indicator inside), and it still advertises afterwards | Printed case + assembled board + cell. |
| T7 Breakaway | Strap and buckle release at the specified force (target 25–40 kgf, record the actual) and don't release below 15 kgf in normal pull | Bought strap + buckle. |
| T8 BLE range | Pod on a collar or water-filled bottle at cow-neck height: ≥95% of payloads received at ≥30 m line of sight (1M PHY); report Coded PHY range | Assembled board + gateway receiver. |
| T9 Payload check | 12 bytes decode correctly; activity byte in 4 mg steps; temperature byte tracks the trend (±15 °C offset allowed, documented) | Assembled board + receiver. |

## Bench-test plan (PPK2 — plan only, no measured numbers yet)
Do these on the 5 prototypes before ordering 30. No number below is a
measurement — each step says what to measure and what pass looks like.
1. **Sleep current:** PPK2 in ampere-meter mode as the supply (3.6 V).
   Firmware in deep sleep, radio off, LEDs off. Record the sleep current,
   then with 10 s and 2 s advertising. Pass bar: sleep within a few µA of
   the 30 µA @12.5 Hz / 40.4 µA @25 Hz planning budget (see
   `POWER_BUDGET.md`); investigate if it is an order of magnitude out.
   Split the residual line (module sleep vs advert vs classification).
2. **TX burst:** PPK2, trigger on advertising. Record peak current and
   burst duration at 1M and Coded PHY S=8. Check the C1+C8 47 µF pulse
   caps hold VDD up (no dip below 2.90 V during a burst — there is no
   supervisor in Cheapest, so the firmware guard is the only protection).
3. **Wake threshold:** assembled board in the pod, PPK2 logging current,
   logic probe on P7 (U2 INT1). Tap/knock the pod with increasing force;
   record the smallest tap that wakes the collar and the WAKE_UP_THS
   value that gives no false wakes in 10 min stationary. Start at
   ~62.5 mg. Repeat hot (~45 °C) and cold (~5 °C).
4. **VBAT guard (v4.4 thresholds):** bench supply in place of the cell.
   Pull VDD down slowly from 3.6 V; record the voltage where the
   low-battery flag sets (expect 3.30 V) and where the radio stops
   (expect 3.05 V, resume 3.10 V). Confirm the P31 switching sequence
   (LOW → 45 ms **sleep** → sample → high-Z) and that a stuck-LOW P31
   draws 1.8 µA (fault case). Confirm no flash writes below 3.30 V and
   chunked writes (≤2 ms chunks, ≥50 ms sleep) above it.
5. **Reed back-power + bleed check (carried from v4.1, extended v4.4):**
   hold the magnet on the marked spot (reed closed, Q2 off). Confirm
   VDD falls to 0 V **within ≤100 ms** (scope — T4), P23 reads 0 V, and
   the total draw from the cell is only the R9 path (~3.6 µA while
   held). Any voltage on P23 or VDD with the reed held means a
   back-power path remains — do not order until it is found. Release
   the magnet and confirm a clean reboot (T4's 20/20).
6. **BLE range:** Coded PHY, 5 boards, in the barn with cows. Walk away
   from a receiver until packets drop; record the distance per board.
   Target 200–400 m per receiver (v2 bar). Also confirm the module starts
   and advertises with P16/P17 unconnected (crystal check, item 8 above).

## Open items
1. **LINK1 has no verified LCSC number** (see "What changed"). Either
   find a 0R 0402 jumper in the JLCPCB library at order time or hand-fit
   a wire link. Costed at ₹1 in the totals.
2. **Reed price tier at 200 unconfirmed** (carried from v2.1). The reed
   line uses the $0.4179 @30 / $0.3772 @100 verified prices; re-check the
   LCSC tier before ordering 200.
3. **Reed footprint is UNVERIFIED** (carried from v2.1). `Reed_59170`
   was derived from the Littelfuse 59170 datasheet drawing, NOT against
   a physical part. Print 1:1 and check against a real switch before
   ordering.
4. **U1 and SW1 have no 3D model** in their footprints (v4.1
   inheritance). The STEP/GLB and the 3D renders show empty pads where
   the module and the reed sit. Add a PB-03F module model and a reed
   model before relying on the STEP for a mechanical check — the case
   fit used the datasheet dimensions, not the STEP.
5. **Module sleep current unresolved** (carried from v4.1): 1 vs
   50.58 µA. Measure on the prototypes (T2) — it dominates the
   "module sleep + advert + classification" residual in the power
   budget.
6. **Duty 43.96%, bare PCB $55/order, DHL $35/order, PCBA fixed fees,
   ENIG $20/$30/order, and the non-PCBA lines (cell ₹133/₹219, strap
   ₹102, gasket/vent/screws ₹54/₹59, fit/test ₹25/₹40) are all UNVERIFIED
   estimates** carried from the brief — re-check them against a live JLC
   quote and real supplier prices before ordering. They move the totals
   more than the parts do.
7. **Firmware VBAT guard cannot see the in-pulse sag** (v4.3-sim finding,
   correction 8) — it samples resting voltage before each advert, so a
   cold cell can sag below 2.90 V during TX while the guard reads
   healthy. v4.4 narrows the exposure (C8, new thresholds, chunked
   writes) but does not remove it. In Cheapest that sag is unguarded;
   in Safer the TPS3839 trips on the pulse (part-dependent at 2.961 V,
   band 2.857–2.974 V). T3 bench is the evidence.
8. **Case mass is an estimate** (0.45× solid at 30% infill) — weigh the
   first print and re-price the case line (₹210) from the real grams.
9. **Q3's tightest pad clearance was exactly at the 0.15 mm rule**
   (Q3 gate/source pads to U1 pins 21/20, 0.15 mm; H2 courtyard margin
   0.05 mm) — **FIXED 2 Dec 2026 (v4.4-fw-3):** Q3 moved +0.3 mm east
   to (29.0, 5.5); pad clearance is now **0.36 mm** (2.4× the rule),
   H2 courtyard margin **0.39 mm** (true polygon; the 0.05 mm was a
   bounding-box-corner estimate). DRC passes with 0 violations; Gerbers
   re-exported. A north move was tried first and failed DRC — the 1.9 mm
   SOT-23 pad pitch vs U1's 2.0 mm pitch caps any y-shift at ~0.20 mm,
   and Q3 pad 3 lands on the /Q2_G diagonal to Q2.
10. **JSCJ 2N7002 datasheet PDF not text-fetched** — the pinout is
    verified against four other manufacturers' 2N7002 datasheets and the
    stock SOT-23 footprint numbering, but confirm the JSCJ drawing
    before ordering (see item 1).
