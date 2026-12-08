# Cow collar pod v4.4 — FIT REPORT

**CASE VERDICT: CASE NOT NEEDED — the case is unchanged from v4.3.**

Generator: `cad.py` (CadQuery 2.8.0, adapted from v4.1 `cad.py`).
The v4.3 case files (`base.step/.stl`, `lid.step/.stl`, `gasket.step/.stl`,
`led_lens.step/.stl`, `pod_assembly.step`, `fit.json`) are copied unchanged
into this pack; `cad.py` itself was updated only to point its OUT path at
this pack (v4.3's copy pointed at `v4.3-pcb/cad`) and to record this verdict.
The lid text still reads "SMART COLLAR v4.3" deliberately — changing it
would be a style change, not a fit change, and the case was not redesigned
for style. The v4.3 fit numbers below are unchanged (the board, U1 position,
J1, D1 and the 4× M2 holes did not move) and were re-verified in this build:
`cad.py` was re-run from a scratch copy with CadQuery 2.8.0 and reproduced
the v4.3 `fit.json` values exactly, and all four STEP solids were read back
(single solid each, bounding boxes as designed).

## v4.4 new-part fit measurements (mm)

Measured analytically from `scripts/design.py` (new part positions) and
`cad.py` (cavity/rim/screw geometry). Pod coords = KiCad 3D with y flipped
(pod_x = design_x − 18, pod_y = 22 − design_y). Board top surface z = 10.5
(PCB_Z 9.5 + 1.0 mm board). Lid plug rim: 1.5 mm-wide ring at the cavity
perimeter (outer 38.4 × 37.4, inner cut 35.4 × 34.4, centre (0, 9.5)),
bottom z = 18.5. Lid underside z = 20. Requirement: ≥ 0.5 mm everywhere.

| Check | Requirement | Result | Pass |
|---|---|---|---|
| C8 (0805, design (14.5, 21.5) → pod (−3.5, 0.5), body 2.0 × 1.25, top z 11.75) to lid plug rim inner edge | ≥ 0.5 | **7.58** (south edge) | yes |
| C8 to lid plug rim bottom (z 18.5) | ≥ 0.5 | **6.75** | yes |
| C8 to lid underside (z 20) | ≥ 0.5 | **8.25** | yes |
| C8 to nearest lid screw (pod (±24, 30)/(±24, −31.5)) | ≥ 0.5 | **35.9** | yes |
| Q3 (SOT-23, design (29.0, 5.5) → pod (11.0, 16.5), body 2.9 × 1.3, top z 11.5) to lid plug rim inner edge | ≥ 0.5 | **5.25** (east edge) | yes |
| Q3 to lid plug rim bottom (z 18.5) | ≥ 0.5 | **7.00** | yes |
| Q3 to lid underside (z 20) | ≥ 0.5 | **8.50** | yes |
| Q3 to nearest lid screw | ≥ 0.5 | **18.7** | yes |
| Q3 courtyard edge to cavity east wall (x 19.5) | ≥ 0.5 | **6.57** | yes |
| R15 (0402, design (27.3, 8.5) → pod (9.3, 13.5), body 1.0 × 0.5, top z 10.95) to lid plug rim inner edge | ≥ 0.5 | **7.90** (east edge) | yes |
| R15 to lid plug rim bottom (z 18.5) | ≥ 0.5 | **7.55** | yes |
| R15 to lid underside (z 20) | ≥ 0.5 | **9.05** | yes |
| R15 to nearest lid screw | ≥ 0.5 | **22.1** | yes |
| C8 to LED window (15.5, 0.5) / vent (0, −6.5) | no overlap | **19.0 / 7.8** | yes |
| LED alignment (D1 unmoved, design (33.5, 21.5) → pod (15.5, 0.5)) | window over D1 | unchanged | yes |
| Cell bay, J1, 4× M2 holes | unmoved | unchanged | yes |

No new part sits under a lid boss or under the lid plug rim. Tightest
new-part clearance is Q3 to the rim inner edge, **5.25 mm** — 10× the
0.5 mm requirement. The case needs no update: no CAD change was made, and
nothing in this section changed the case files.

**2 Dec 2026 (fix round v4.4-fw-3):** Q3 moved +0.3 mm east, (28.7, 5.5) →
(29.0, 5.5), to lift its pad clearance to U1 from 0.15 mm (exactly at the
DRC rule) to 0.36 mm. The move cost 0.30 mm on every east-side fit number
above (rim 5.55 → 5.25, screw 19.0 → 18.7, cavity wall 6.87 → 6.57) and
0.23 mm of H2 courtyard margin (0.62 → 0.39 mm, true polygon); all still
pass by ≥10×. A north move was tried first and failed DRC (the 1.9 mm
SOT-23 pad pitch vs U1's 2.0 mm pitch caps any y-shift at ~0.20 mm, and
Q3 pad 3 lands on the /Q2_G diagonal to Q2).

## v4.3 fit measurements (unchanged, re-verified 1 Dec 2026)

| Check | Requirement | Result | Pass |
|---|---|---|---|
| Module overhang clearance (tip y +27.6 → cavity north +28.5) | ≥ 0.5 | **0.9** | yes |
| Board clearance W / E (cavity 39 wide vs board 36) | ≥ 0.5 | **1.5 / 1.5** | yes |
| Board clearance S (board −8.0 → cavity −9.5) | ≥ 0.5 | **1.5** | yes |
| Board clearance N (board +22.0 → cavity +28.5; module governs) | ≥ 0.5 | 6.5 | yes |
| Cell bay vs ER14505 (50.5 × Ø14.5) | bay 54.0 × 16.5 | end **1.75**, radial **1.0** | yes |
| Cell-bay end walls (outer 58 wide vs bay 54) | ≥ 1.0 | **2.0** | yes |
| Lid to cell top (cell top z 17.5 → lid underside z 20) | ≥ 0.5 | **2.5** | yes |
| Lid to board top (board top z 11.1 → lid underside z 20) | ≥ 0.5 | 8.9 | yes |
| Lid plug rim to tallest part (plug bottom z 18.5, part top ~13.5) | ≥ 0.5 | ~5.0 | yes |
| Cell → J1 wire (divider channel, under board) | routable | **44.6** via waypoints | yes |

No clearance is below 0.5 mm. Tightest overall remains the module-tip
overhang clearance, 0.9 mm — do not shrink the cavity north wall.

## Case (unchanged from v4.3)

- **Parts:** base with a sealed cell bay + lid ONLY. No hatch, no printed
  buckles, no breakaway link, no extra screws (**4 × M2 self-tappers**).
- **Material:** UV-stable ASA FDM. One lid gasket (1 mm silicone or
  printed TPU) + vent.
- **Outer size 58 × 68 mm**. Board cavity 39 × 38, cell bay 54 × 16.5
  for the ER14505 (50.5 × Ø14.5 mm).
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
  `cad/FIT_REPORT.md`, `cad/cad.py` (CadQuery 2.8.0 generator).

## Verification (1 Dec 2026)

All four solids read back from their exported STEP files: valid, single
solid each, bounding boxes as designed (base 58×68, z −7…20 including
strap bars; lid 58×68, z 18.5…23; gasket 45.4×44.4, z 19.2…20.2; lens
4.8×2.8, z 18.8…22.9). Point probes confirmed: LED window, vent and lid
screw holes pierce the lid; lid plug rim present, cutout open; board
cavity and cell bay are voids; floor solid; divider channel open; PCB
standoffs present with M2 pilots; strap bars present with an open tunnel
under each. (v4.3 verification, re-checked by read-back in this build.)

## Open items

- IP67 untested (gasket + vent membrane are unvalidated).
- Strap webbing + POM buckle are bought parts, not modelled (buckle doubles
  as the breakaway link; breakaway force to be measured on the bought buckle,
  not assumed).
- LED lens is a clear-PC insert; print/buy separately from the ASA parts.
- Lid text reads "SMART COLLAR v4.3" (the v4.3 case, unchanged). If a future
  revision ever changes the case, update the text with it.
