# v4.4 PCB build — status checkpoint (1 Dec 2026)

Build COMPLETE. v4.4 is a simulation-fix fork of the finished v4.3 pack
(`../v4.3-pcb/`, untouched); v4.4 lives in `v4.4-pcb/`.
v1/v2/v2.1/v3/v4/v4.1/v4.2/v4.3 packs untouched. **This is NOT MooSense V4** —
the Drive folder "Smart Cow Collar / v4" holds MooSense's V4; nothing is
written to Drive. Nothing bought, ordered, paid, published, or shared.
Raju authorized this build ("Yes, build v4.4").

## Final state (1 Dec 2026, 00:47 UTC)
- **ERC: 0 errors, 0 warnings. DRC: 0 violations, 0 unconnected pads,
  0 footprint errors, 0 schematic-parity issues.** (`mfg/ERC_report.txt`,
  `mfg/DRC_report.txt`, KiCad 9.0.9.)
- **Board: 36 × 30 mm** (confirmed by the STEP bounding box, exactly
  36.00 × 30.00 mm), 2 layers, 1.0 mm FR-4, 4 × M2 holes, U1 antenna
  overhang 5 mm + keep-out.
- **Netlist hand-checked:** 28 nets, 33 components; /VDD_BLEED = Q3-3 +
  R15-2 only; /Q2_G = Q2-1 + Q3-1 + R9-1 + SW1-1; /VDD includes C8-1
  and R15-1.
- **Routing:** Freerouting 2.6.0, optimizer score 34.46, router score
  1000.00, 82 vias, 265 segments, 589.73 mm trace, 0 unrouted,
  0 violations. **First build run passed all gates** (v4.3 took 8 runs).
- **Case: VERDICT — CASE NOT NEEDED.** The v4.3 case is unchanged;
  new-part clearances measured (tightest Q3 to lid plug rim, 5.25 mm).
  2-part ASA, 58 × 68 mm outer, ~25.4 g at 30% infill.
  `cad/FIT_REPORT.md`.
- **Cost (Standard PCBA both variants, recomputed + hand-checked):**
  Cheapest ₹1,517 @30 / ₹909 @200; Safer ₹1,730 @30 / ₹1,102 @200.
  Delta vs restated v4.3: +₹103 @30 / +₹29 @200 (both variants).
  Cheapest @200 meets the ₹1,000 target; Safer @200 is ₹102 over it.
- **Exports regenerated** by `scripts/export.sh` (00:47 UTC): Gerbers zip
  (14 files, job file Finish = ENIG), schematic PDF, STEP, GLB,
  BOM_JLCPCB / CPL_JLCPCB / BOM_JLCPCB_Safer / CPL_JLCPCB_Safer /
  BOM_full / BOM_priced, 2D top/bottom PDF+PNG, 3D top/bottom PNG.
- **Zip:** `~/workspace/cow-collar-v4.4-pcb.zip` (see "Packaging").

## What v4.4 changes vs v4.3
1. **Added:** C8 47 µF 0805 on VDD (same part as C1, C16780) at
   (14.5, 21.5), with 2 GND vias (preroute (16.2, 21.5) + (15.45, 23.0)).
   Total VDD bulk 104 µF nominal.
2. **Added:** Q3 2N7002 SOT-23 (C8545, Basic verified) at (29.0, 5.5) +
   R15 1k 0402 (C11702, same as R4) at (27.3, 8.5); new net /VDD_BLEED
   (Q3-3 + R15-2); Q3 gate → /Q2_G. Magnet-reset bleed, 0 µA with the
   reed open, ~46 ms reset with the reed held (sim). (Q3 was (28.7, 5.5)
   at v4.4 release; moved +0.3 mm east 2 Dec 2026, fix round v4.4-fw-3,
   for pad clearance — see the placement analysis below.)
3. **Changed:** PCB finish ENIG (job file + job note; v4.3 said "None").
4. **Changed (documentation only, no firmware code written):** battery
   guard thresholds 3.30 V / 3.05 V / resume 3.10 V, 60 s re-check,
   sleep during the 45 ms settle, chunked flash writes, 50 ms post-TX
   sample blank; continuous 12.5 Hz sampling never gated on INT1;
   register table (WAKE_UP_DUR 0x01 = 40.96 s); payload byte 7 in 4 mg
   steps, byte 8 temperature trend-only.
5. **Kept:** LINK1 as a 0R 0402 hand-fit footprint (the brief's preferred
   copper trace bridge was NOT used — it cannot be DNP in Safer on the
   same PCB); C7 = C15195, C3–C5 (C6 DNP) = C1525; pin map, board size,
   case — all unchanged.
6. **Cost model:** live LCSC tiers (30 Nov 2026 verifier relay);
   corrected Standard fee basis ($1.53/unique, no Extended fee — the
   $3.07 fee is the Economic rate); ENIG $20/$30 per order EST.

## Q3/R15 placement analysis (the only tight spot on the board)
The top-right corner is the only free top-side area, and it is crowded:
Q2 (33.5, 8.5), R9 (33.5, 12.5), LINK1 (30, 9), Q1 DNP (30, 12.5), R1
DNP (30, 16), U6 DNP (33, 17), C6 DNP (31, 20), D1 (33.5, 21.5), H2
mounting hole (33, 3) with a r 2.45 mm courtyard circle. SOT-23
courtyard is 3.86 × 3.4 mm — Q3 cannot sit at x = 33.5 between R9 and
U6 (their courtyards leave no 3.4 mm-tall slot), and (33.5, 4.5) hits
the H2 courtyard. Q3 at **(29.0, 5.5) rot 0** is the only top-side spot
that clears everything: U1 courtyard by 0.82 mm, H2 courtyard circle
by 0.39 mm (true polygon; the earlier 0.05 mm was a bounding-box-corner
estimate), Q2 courtyard by 1.15 mm, LINK1 courtyard by 1.33 mm. Its
gate/source pads sit between U1's right-edge pads 22/21/20 with
**0.36 mm min clearance, 2.4× the 0.15 mm DRC rule** (DRC passes,
0 violations, KiCad 9.0.9, 2 Dec 2026). R15 at **(27.3, 8.5) rot 0**
clears the U1 courtyard by 0.12 mm and LINK1's by 0.84 mm; its pads
clear U1 pads 20/19 by 0.20 mm. Bottom side was not used (it would
need a two-sided assembly quote). If a future re-route moves Q3,
re-check the Q3↔U1 pad clearance and the H2 courtyard margin first.

**2 Dec 2026 (fix round v4.4-fw-3) — Q3 moved +0.3 mm east:**
at release Q3 was (28.7, 5.5) with 0.15 mm pad clearance, exactly at
the DRC rule. The move lifts it to 0.36 mm (measured from the board
file: pads 1/2 to U1 pins 21/20, 0.358 mm min). A north move was tried
first on a scratch copy and FAILED DRC with 4 violations: the 1.9 mm
SOT-23 pad pitch vs U1's 2.0 mm pitch caps any y-shift at ~0.20 mm
(pad 2 drops to 0.025 mm from pin 21, pad 1 to 0.052 mm from pin 22),
and pad 3 lands on the /Q2_G diagonal to Q2 (short + solder-mask
bridge). The east move instead shifts the /Q2_G diagonal and the
/VDD_BLEED pair east with Q3 (7 board-file edits: footprint + 6 trace
endpoints) and passes DRC clean. Cost of the move: H2 courtyard margin
0.62 → 0.39 mm, Q2 courtyard 1.34 → 1.15 mm, case-fit east numbers
−0.30 mm (rim 5.55 → 5.25, screw 19.0 → 18.7, cavity wall 6.87 → 6.57);
all still pass by ≥10×. Gerbers, drill, pos, BOM, schematic, ERC/DRC,
STEP/GLB and the JLC zip were all re-exported after the move (export.sh,
KiCad 9.0.9).

## Verification-driven corrections (verification relay, 30 Nov 2026)
- C8545 is **Basic** on JLCPCB (confirmed). Pinout 1=G, 2=S, 3=D
  confirmed against Vishay/ON Semi/NXP/Diodes Inc. 2N7002 datasheets;
  the JSCJ PDF itself could not be text-fetched — confirm the JSCJ
  drawing before ordering.
- Live LCSC tiers used (not the brief's jlcsearch snapshot prices):
  C8 $0.0419 (not $0.1021), Q3 $0.0153 @50 (not $0.0173, no @100 tier),
  R15 $0.0010; small passives re-based (C1525 $0.0035, C15195 $0.0044,
  C2286 $0.0078, C19702 $0.0085 @200 tier, C26083 $0.0011, C25741
  $0.0013, C96333 @200 $0.5916).
- Standard PCBA charges $1.53/unique (Basic or Extended); the $3.07
  Extended fee is the Economic rate. v4.3 restated on the corrected
  basis for the delta.
- Grok's v4.3 baseline (₹1,183/₹1,091) does not match our recomputed
  v4.3 — Grok's absolute v4.4 totals (₹1,128 @200 Cheapest) are NOT
  reused.
- TPS3839 stock thin (370 on LCSC) — re-check before 200× Safer.
  LIS2DW12: MSL 3, X-ray inspection required.
- LINK1 copper bridge not used (cannot be DNP in Safer). LINK1 0R LCSC
  number still not found (out of the verifier's scope).
- v4.3 correction 7 (guard blindness) addressed by the new thresholds,
  C8 and chunked flash writes; T7 bench is still the evidence.
  v4.3 correction 8 (2.965 V dip) stays withdrawn.

## Build history (1 run of scripts/build_all.sh, 1 Dec 2026)
- **Run 1 (~00:45 UTC): ERC 0/0; DRC 0/0/0; schematic parity 0.
  Final gates MET on the first run.** Freerouting optimizer score
  34.46, router score 1000.00, 0 unrouted, 0 violations. No DRC
  iteration was needed: the C8/Q3/R15 placements, the C8 two-via fanout
  and the fixup starved-pad additions (C8-2, Q3-2) all passed first
  time. (v4.3 took 8 runs — the v4.4 changes added no new DRC
  failure mode.)

## KiCad environment (1 Dec 2026)
- KiCad had reverted to system 7.0.11 again after a VM restart (same
  wipe as 30 Nov 2026). **9.0.9 was reinstalled ~00:40 UTC** from the
  saved debs at `~/workspace/kicad-9.0.9-debs/` (`sudo dpkg -i` the four
  debs). `kicad-cli --version` = 9.0.9. A future restart may revert
  KiCad again — reinstall from there if so.
- CadQuery was not installed in this VM (the v4.3 build had it, the
  wipe took it). Installed CadQuery 2.8.0 via pip
  (`pip3 install --user --break-system-packages cadquery`; importable
  with `PYTHONPATH=/home/hatch/.local/lib/python3.12/site-packages`
  because Python running as root ignores the user site dir).
- **Incident during this build (fixed, no harm):** the v4.4 `cad.py`
  copy still had v4.3's hardcoded `OUT=.../v4.3-pcb/cad`, and a
  verification re-run of `cad.py` from /tmp rewrote v4.3-pcb/cad's
  STEP/STL/fit.json (same generator, same CadQuery 2.8.0 — the printed
  volumes matched v4.3 exactly: base 40.18, lid 11.76, gasket 0.26,
  lens 0.05 cm³, so the geometry was identical and only file bytes
  churned). The v4.3 files were restored byte-identical from the v4.4
  fork copies (made before the run — md5s now match pairwise).
  v4.4's `cad.py` OUT now points at `v4.4-pcb/cad` so this cannot recur.
  Lesson: never run a copied generator without checking its OUT path
  first.

## Case CAD (v4.4 verdict: NOT NEEDED, 1 Dec 2026)
- The v4.3 case files are copied unchanged (STEP/STL/fit.json). The lid
  text still reads "SMART COLLAR v4.3" deliberately (style, not fit).
- New-part fit measured analytically from design.py + cad.py geometry:
  Q3 to lid plug rim inner edge **5.25 mm** (tightest new-part
  clearance); C8 to rim bottom 6.75 mm, to lid underside 8.25 mm;
  R15 to rim 7.90 mm; nearest lid screw 18.7 mm from Q3; C8 to LED
  window 19.0 mm, to vent 7.8 mm. No new part sits under a lid boss or
  under the plug rim. All ≥0.5 mm by ≥10×. (Q3 numbers updated 2 Dec
  2026 for the +0.3 mm east move; the case itself is unchanged.)
- v4.3 fit numbers unchanged and re-verified: `cad.py` re-run from a
  scratch copy with CadQuery 2.8.0 reproduced the v4.3 `fit.json`
  values exactly; all four STEP solids read back (single solid each,
  bboxes as designed: base 58×68, lid 58×68, gasket 45.4×44.4, lens
  4.8×2.8).
- Mass @30% infill (est): base 19.3 g, lid 5.7 g, gasket ~0.3 g,
  lens ~0.1 g → **total ~25.4 g**.
- Open case items: IP67 untested; strap webbing + POM buckle are bought
  parts, not modelled; LED lens is a clear-PC insert.

## Cost (recomputed 1 Dec 2026 — see README "Cost reconciliation")
- Script (`scripts/bom_priced.py`) + hand calc agree exactly:
  Cheapest ₹1,517 @30 / ₹909 @200; Safer ₹1,730 @30 / ₹1,102 @200.
- Delta vs restated v4.3 (₹1,414/₹880; ₹1,627/₹1,073): **+₹103 @30 /
  +₹29 @200** both variants (parts +₹7.7 + feeder + ENIG).
- Standard PCBA both variants (Economic NOT orderable — U1/U2 are
  "Standard Only"). Unique fitted LCSC parts: 13 Cheapest, 15 Safer
  (not 16 — Q1 shares Q2's C15127 feeder slot). Extended: 3 Cheapest
  (U1, U2, SW1), 4 Safer (+U6). Q3 is the only new unique part
  (+$1.53/order feeder).
- Parts $/board: Cheapest $2.3640 @30 / $2.0743 @200; Safer $3.0778 @30 /
  $2.7192 @200. PCBA fixed $53.66 / $56.72 per order (corrected basis:
  $1.53/unique, no Extended fee). JLC landed $322.32 / $831.85
  (Cheapest) and $357.55 / $1,021.93 (Safer). ENIG $20/$30 per order
  EST inside the goods value.
- Case line ₹210 both variants (measured ~25.4 g). Non-JLC lines:
  Cheapest ₹525 (case 210 + cell 133 + strap 102 + gasket 54 + fit 25
  + LINK1 1); Safer ₹630 (case 210 + cell 219 + strap 102 + gasket 59
  + fit 40).
- Unverified: duty 43.96%, bare PCB $55/order EST, DHL $35/order EST,
  PCBA fixed fees EST, ENIG $20/$30/order EST, cell ₹133/₹219, strap
  ₹102, gasket ₹54/₹59 EST, fit ₹25/₹40 EST. @200 uses the @100 LCSC
  tier as a conservative proxy; Q3 uses the @50 tier ($0.0153).

## Images (regenerated 1 Dec 2026, 00:47 UTC)
- 2D top/bottom PDF + PNG via `kicad-cli pcb export pdf` + `pdftoppm`
  (200 dpi). Visually checked: top shows the 36×30 board, silk
  `COW COLLAR v4.4`, C1 + C8 side by side, Q3/R15 top-right, U1
  keep-out, R13/C7/R14 stack, MAGNET text, mounting holes; bottom shows
  the B.Cu pour + stitch vias, no bottom components.
- 3D top/bottom PNG via `scripts/render_3d.py` (CadQuery tessellation of
  the exported STEP + matplotlib isometric render; headless — no
  raytracer in this VM). U1/SW1 appear as empty pads (no 3D model — see
  open item 4).
- `export.sh` now includes the ENIG job-file step, the job note, the
  Safer JLC files and `pos_all.csv` (see "export.sh changes" below).

## export.sh / jlc_files.py / bom_priced.py changes (1 Dec 2026)
- **ENIG:** `export.sh` sets the Gerber job file
  `GeneralSpecs.Finish` to `"ENIG"` (kicad-cli writes `"None"`; there is
  no finish setting in board setup) and verifies it with grep, then
  writes `mfg/JOB_NOTE_JLCPCB.txt` (paste into the JLCPCB order notes:
  ENIG, Standard PCBA, top side only, preview checks, TPS3839 stock
  note). The first export run caught the nesting: `Finish` lives under
  `GeneralSpecs`, not at the top level of the .gbrjob JSON.
- **Safer JLC files:** `export.sh` also exports `mfg/pos_all.csv`
  (all footprints incl. DNP) and `jlc_files.py` writes
  `BOM_JLCPCB_Safer.csv` + `CPL_JLCPCB_Safer.csv` (25 refs: the 20
  Cheapest refs + C6/Q1/R1/R8/U6). The five Safer-DNP CPL rows are built
  from `design.py` positions — gen_pcb.py marks DNP footprints
  FP_EXCLUDE_FROM_POS_FILES, so no kicad-cli pos export lists them
  (pos_all.csv was verified to lack them before this fix).
- **bom_priced.py:** live LCSC tiers (verifier relay 30 Nov 2026);
  corrected Standard fee basis ($1.53/unique, no Extended fee);
  ENIG $20/$30 per order inside the goods value; v4.3 restated on the
  same corrected basis for the delta; per-variant ENIG line in
  BOM_priced.csv.
- **jlc_files.py / bom_priced.py DNP handling unchanged:** DNP is
  decided per designator from design.py (the grouped bom_raw.csv DNP
  flag is ambiguous for mixed groups like Q1/Q2).

## Packaging
- Zip at `~/workspace/cow-collar-v4.4-pcb.zip` (see README "Files" for
  contents). Excludes `tools/` and `__pycache__`. Integrity-tested with
  `unzip -t`.
- Probe scripts (`scripts/probe.py`, `probe2.py`, `probe3.py`) are
  read-only DRC-diagnosis probes — kept in the pack for the next rebuild,
  not part of the deliverable fabrication files.

## Open items (see README for the full list)
1. LINK1 has no verified LCSC number — find a 0R 0402 jumper in the
   JLCPCB library at order time or hand-fit a wire link.
2. Reed price tier at 200 unconfirmed; reed footprint unverified.
3. U1 and SW1 have no 3D model in their footprints (v4.1 inheritance).
4. Module sleep current unresolved (1 vs 50.58 µA) — measure on the
   prototypes (T2).
5. Duty 43.96%, bare PCB $55, DHL $35, PCBA fixed fees, ENIG $20/$30,
   cell/strap/gasket/fit lines are all unverified estimates — re-check
   at order time.
6. JSCJ 2N7002 datasheet PDF not text-fetched — confirm the JSCJ
   drawing before ordering (pinout verified against four other
   manufacturers' datasheets).
7. Q3's tightest pad clearance was exactly at the 0.15 mm DRC rule —
   **FIXED 2 Dec 2026 (v4.4-fw-3):** Q3 moved +0.3 mm east to (29.0, 5.5);
   pad clearance now 0.36 mm, H2 courtyard margin 0.39 mm (true polygon).
   DRC 0 violations; Gerbers re-exported.
8. TPS3839 stock thin (370 on LCSC 30 Nov 2026) — re-check before 200×
   Safer.
9. Case mass is an estimate — weigh the first print.
10. No bench test (T1–T9) has been run — no assembled board exists yet.
