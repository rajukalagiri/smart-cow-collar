# Smart Cow Collar — v4.5

Smart BLE behaviour collar for the Koratla dairy farm (Jagtial district,
Telangana, India). Firmware version **v4.5-fw-2**.

Hardware: PB-03F module (Phyplus PHY6252) + LIS2DW12 accelerometer +
ER14505 primary lithium cell. The collar broadcasts a non-connectable BLE
advertisement every 10 seconds carrying a 12-byte per-minute behaviour
summary (eat / rumination / rest / walk seconds, posture, activity,
temperature trend, battery, sequence) plus a 2-byte collar ID.
Board: 36 × 30 mm, 2-layer, 1.0 mm FR-4, ENIG. No connectors fitted;
programming is via TC2030 pads (J3) and SWD.

## Layout

- `firmware/` — C firmware for the PHY6252 (`src/`), host tests (`host/`),
  and docs (`docs/` — build, flashing, bench test plan, power budget).
  The target sources need the Keil SDK; the host tests build with native gcc.
- `pcb/` — KiCad 9 design (`kicad/`), Gerbers + drill (`gerbers/`),
  BOM/CPL CSVs, power budget, and the case CAD references.
  The `pcb/tools/` folder (JDK runtime + FreeRouting) is NOT in this repo;
  download those tools separately if you need to re-route.
- `brief/` — design brief, change lists, round-3 assessment, round-4 fix
  list, and review notes.
- `sim/` — simulation and classifier evaluation scripts, reports, and
  result files. The underlying datasets are Zenodo 5849025 (Japanese Black)
  and Zenodo 13259482 (ActBeCalf).
- `docs/gateway/` — collar-to-dashboard gateway plan: 12 ESP32 gateways
  forwarding per-minute summaries over wired Ethernet + MQTT to a Pi 5 hub.

## Host tests

```sh
cd firmware/host
make run LOCO_PY=<path-to-python-with-scikit-learn>
```

All 15 host tests pass from a clean build (verified 2026-12-04, exit 0,
zero warnings). `LOCO_PY` must point at a Python with scikit-learn; the
system python3 has none. The `make run` target rebuilds the test binaries
in place — they are build outputs and are not committed.

## Target build (Keil)

No `.hex` can be built on a Linux VM. The target build needs Keil MDK +
ARM Compiler 5 on Windows; see `firmware/docs/BUILD.md`. No `.hex`, `.bin`,
or map file exists yet, and nothing in this repo has been flashed to a
physical board. There is no physical collar board yet.

## Open blockers — read before building anything

- **No Keil build / `.hex` / map.** Host tests only.
- **Company ID still 0xFFFF** (test/reserved only). A registered Bluetooth
  company ID is required before any pilot; do not ship with 0xFFFF.
- **Classifier targets NOT met on real cows.** Shipped single depth-6 tree,
  rotated LOCO on 6 real cows: rumination recall 0.830, worst 5% 0.642,
  against targets of 0.85 / 0.75. A per-herd re-fit and labelled
  heat/calving data are required before shipping heat alerts or relying on
  the classifier in the field.
- **ER14505 battery is provisional.** It departs from the original 18650
  specification (deliberate v2 decision: charging 200 collars is an
  operation, heat ageing at 45 °C, cost, stock). Not separately confirmed
  for production.
- **DO NOT manufacture 200 units from this release.**

## What is NOT in this repo

- **Binary assets** — case STEP/STL files, datasheet PDFs, and the PCB
  Gerber/zip archives live in the local v4.5 folder and the Drive zips,
  not here. `push_files` carries text only.
- **Phyplus SDK** — external, not included. GitHub mirror:
  `xuhongv/PHY6252_6222_SDK`. The firmware carries its own bit-bang I2C
  because the SDK's `i2c_io.c` is broken.
- **Tools** — the JDK runtime and FreeRouting jar under `pcb/tools/`
  (~255 MB of reproducible downloads) are excluded; re-download them.
- **Sim feature CSVs** — three large regenerable files are excluded
  (`sim/outputs/features_v44_12.5hz_10s.csv`,
  `sim/outputs/baseline/features_v44_baseline_12.5hz_10s.csv`,
  `sim/outputs/features_v44_25.0hz_10s.csv`, 13.6 MB together).
  Re-generate them by re-running the sim scripts against the Zenodo
  datasets above.
- **Host test binaries** — compiled in place by `make run`; not committed.
