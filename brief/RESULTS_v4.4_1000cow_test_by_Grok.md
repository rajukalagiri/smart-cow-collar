# MUSE v4.4 collar: 1,000-cow herd test (simulation), 30 Nov 2026

Design under test: v4.3 board plus the v4.4 fixes (`/workspace/muse/v4.4/MUSE_v4.4_change_list.txt`): second 47 µF (C8), 2N7002 + 1 kΩ magnet bleed, new battery guard (radio off <3.05 V, flash ≥3.30 V), continuous sampling at 12.5 Hz, activity byte in 4 mg steps, 12-byte per-minute payload, 10 s adverts.
Everything here is simulation on the box. No public 1,000-cow accelerometer dataset exists, so the herd is **virtual**, built from real recordings. A second, larger real dataset (21 dairy cows) was used to validate the classifier.

## Data and assumptions
- **Source recordings:** Zenodo 5849025 (Ito et al., 6 Japanese Black cows, neck collar, 25 Hz, video-labelled, CC BY-NC-ND). Every virtual-cow window is a real 10 s window. It is predicted by a model trained only on the *other* real cows (leave-one-source-cow-out), so there is no leakage.
- **1,000 virtual cows.** Each cow gets:
  - a time budget from a Dirichlet distribution, mean eat 22% / rest 43% / ruminate 32% / walk 3%, concentration 40. That gives rumination 7.7 h/d ± 1.8 h (sd), typical of stall-fed dairy.
  - a collar rotation: roll N(0, 20°), pitch N(0, 10°), yaw N(0, 10°). This models a collar slipping round the neck with a counterweight.
  - mounting looseness: the motion signal scaled by a factor with a ±15% (log-normal) spread.
  - LIS2DW12 zero-g bias N(0, 20 mg) per axis (datasheet typical), sensitivity ±1%, LP1 noise 4.5 mg × U(0.8–1.4).
  - 300 windows (50 min) drawn per its time budget.
- **Real validation:** Zenodo 6784671 (Bloch et al. 2022, CC BY 4.0), 21 Finnish dairy cows, RuuviTag neck tags at 25 Hz, labels feeding / ruminating / other. 21,998 10 s windows, re-sampled to the LIS2DW12 at 12.5 Hz. BLE packet gaps were interpolated (≥40% samples present).
- **Radio:**
  - 1,000 collars, legacy non-connectable adverts (25-byte PDU, 280 µs on 1M PHY), every 10 s plus the BLE advDelay of 0–10 ms, RC clock error sd 100 ppm.
  - TX 0 dBm with −5 dB for the PCB antenna and body loss; gateway +2 dBi, −95 dBm (1M) / −103 dBm (Coded S8).
  - Path loss: n = 3.0, σ 7 dB inside the barn (steel and cow bodies); n = 2.4, σ 6 dB in the open; +8 dB through the barn wall; per-packet fading 4 dB; 10 dB capture; 2% external loss.
  - Barn: 28 m wide × 360 m (1,000 head at ~10 m²/head). Gateways on the ridge at 5 m, pasture poles at 6 m.
  - Coded PHY is modelled as a single 2.5 ms packet, which is pessimistic for collisions.
- **Battery:**
  - ER14505 usable 1,890 mAh ± 5%; self-discharge 1%/yr at 25 °C, doubling every 10 °C.
  - Collar temperature: Hyderabad monthly min/max normals + 4 °C body warming ± 2 °C per cow.
  - Current per collar: LIS 1.0 µA ± 10%, FIFO 10.3 µA ± 15%, advert 4.4 µA ± 10%, classifier/other 11.3 µA ± 15%, PHY6252 sleep 3 µA log-normal (σ 0.3) doubling every 15 °C. Total ≈30 µA, as in the v4.3/v4.4 budget.
  - ESR: 15 Ω median (log-normal σ 0.5) × e^(0.035·(25−T)) × end-of-life rise × passivation (median ×5, clears in ~3 days).
  - Brown-out = any advert (10 mA / 2 ms) with VDD < 2.7 V while the guard allows the radio. Derated capacitance: v4.3 ≈31 µF, v4.4 ≈56 µF.

## 1. Classifier across 1,000 cows. Plot: `herd_classifier_1000cows.png`

| Config | Herd mean acc | Median | Worst 5% of cows | Worst cow | Eating | Resting | Ruminating (worst 5%) | Walking | Rumination-time error, median / 95th pct |
|---|---|---|---|---|---|---|---|---|---|
| **A: v4.4 firmware as specified** | 64% | 64% | ≤45% (mean 40%) | 27% | 56% | 87% | **39%** (0%) | 80% | 65% / 100% |
| B: + model trained with random collar mounts | 76% | 77% | ≤65% | 44% | 51% | 84% | 80% (41%) | 89% | 11% / 58% |
| **C: B + per-collar gravity calibration** | **77%** | 77% | ≤69% (mean 66%) | 56% | 46% | 86% | **86% (75%)** | 95% | **6% / 23%** |
| Real 21 dairy cows (Zenodo 6784671), as-is | 81% | — | worst 10% ≤76% | 70% | 93% (feeding) | — | 87% (worst cow 47%) | — | — |
| Real 21 dairy cows, with gravity calibration | 81% | — | ≤76% | 70% | 93% | — | 88% (cow median 90%) | — | — |

| Test | Result |
|---|---|
| Classifier as specified, across a herd | **FAIL.** The posture features are orientation-dependent. A collar rotated ±20° breaks rumination (39% recall) and is wrong by 65% on rumination minutes for the median cow |
| With mount-augmented training + gravity calibration | **PASS for rumination** (86% herd mean; the worst 5% of cows still 75%; rumination-minutes error 6% median). **MARGINAL overall** (77% vs 80% target). Eating is the weak class (46%): the source data has only 137 grazing-beef eating windows |
| Real 21-cow dairy validation | **PASS.** 81% overall, rumination 87–88%, feeding 93%, worst cow 70%. Same tag mount on every cow, so the rotation problem didn't show here |
| 12.5 Hz continuous, activity 4 mg steps | **PASS.** The activity byte clips in 0.05% of windows (was 0.4% at 2 mg on this herd; p99 VeDBA 324 mg) |

## 2. Radio, 1,000 collars. Plot: `herd_radio_gateways.png`

| Scenario | Gateways | Single advert received | Per-minute payload delivered | Worst-5% collar | Worst collar | Latency median / p95 |
|---|---|---|---|---|---|---|
| Stall-fed, barn GWs every 20 m | 18 | 99.7% | 100% | 100% | 100% | 4.9 / 9.5 s |
| **Stall-fed, every 30 m (recommended)** | **12** | 99.3% | **99.996%** | 100% | 96.3% | **5.0 / 9.5 s** |
| Stall-fed, every 40 m | 9 | 98.9% | 99.99% | 100% | 92.6% | 5.0 / 9.7 s |
| Stall-fed, every 60 m | 6 | 96.8% | 99.93% | 100% | 66.7% | 5.1 / 9.9 s |
| Stall-fed, every 90 m | 4 | 89.2% | 98.4% | 88.9% | 48.1% | 5.5 / 16.9 s |
| 20% of cows out to 500 m, barn GWs only | 12 | 85.1% | **90.0%** (FAIL) | 66.7% | 3.7% | — |
| 20% out, + 1M pasture poles on a 200 m grid | 12 + 31 | 99.4% | 100% | 100% | 96.3% | 5.0 / 9.6 s |
| 20% out, + Coded S8 poles on a 300 m grid | 12 + 13 | 93.3% | 99.8% | 100% | 92.6% | 5.4 / 13.5 s |
| 20% out, + Coded S8 poles on a 400 m grid | 12 + 8 | 91.9% | 99.6% | 96.3% | 85.2% | 5.4 / 15.7 s |

Advert collisions (same-channel overlap): 5.5% at 10 s for 1,000 collars. At 5 s it's 10.7% (latency 2.6 s, double the advert energy); at 20 s it's 2.6% (latency 10.3 s); at 60 s, 1.0% (latency 30 s, and only one copy per minute). Busiest gateway: ~35 adverts/s, easy for an ESP32 or Raspberry Pi scanner.

Batch magnet-reset of 100 collars at the same instant:
- with advDelay but no random start: collisions 11.7%, delivery still 100%.
- without advDelay (non-compliant firmware): 12 collars <95% delivery, worst 50%.
- with a random 0–10 s start offset: back to 5.4%.

| Test | Result |
|---|---|
| Stall-fed barn, 12 gateways at 30 m spacing | **PASS** (99.996% per-minute delivery; every collar ≥96%) |
| Cows within 500 m of the shed | **FAIL with barn gateways only.** Needs ~31 extra 1M poles (200 m grid) or ~13 Coded-PHY poles (300 m), or store-and-forward firmware (below) |
| Latency | **PASS.** Median 5 s, p95 9.5 s after each minute ends |
| Per-minute cadence at 10 s adverts | **PASS. Keep it.** The 6 repeats per minute absorb the 5.5% collisions. Keep the advDelay jitter (mandatory) and add a random start offset after reset. Don't change the interval |

## 3. Battery, 1,000 cells. Plot: `herd_battery_1000cells.png`

| Scenario | Median life | 1st pct | Worst | ≥12 months | Collars with any advert <2.7 V (whole life) |
|---|---|---|---|---|---|
| **v4.4, Telangana, sleep 3 µA** | **6.2 yr** | 5.0 yr | **4.8 yr** | **100%** | **0%** (0 events) |
| v4.4, cold stress (20 °C colder for 4 winter months, 2× ESR) | 6.5 yr | 5.3 yr | 4.7 yr | 100% | 0% |
| v4.4, PHY6252 sleep 50 µA (open bench question) | 2.2 yr | 1.27 yr | 0.97 yr | 99.8% (2 collars short) | 0% |
| v4.3 caps (57 µF), Telangana | 6.2 yr | 5.1 yr | 4.8 yr | 100% | **69%** (mean 60,656 adverts, mostly near end of life) |
| v4.3 caps, cold stress | 6.5 yr | 5.3 yr | 4.8 yr | 100% | **97%** (mean 215,612) |

There were no events below 1.8 V (the hard chip limit) in any scenario.

| Test | Result |
|---|---|
| ≥12 months across 1,000 cells | **PASS** (100%; worst 4.8 yr). Only 99.8% if the PHY6252 sleep current is really 50 µA, so T2 must measure it |
| Brown-outs with the second 47 µF | **PASS.** 0 events vs 69–97% of collars with the v4.3 capacitors |

## 4. Gateway and server load

| Item | Per day | Per year |
|---|---|---|
| Adverts transmitted (1,000 collars × 8,640) | 8.64 M | 3.15 B |
| Gateway receptions (12 barn GWs, ~1–3 GWs hear each advert) | ~10–25 M raw | — |
| **Unique payloads after gateway de-duplication (collar + sequence)** | **1.44 M** | 526 M |
| Uplink (MQTT, ~120 B JSON per payload) | ~173 MB (≈2 kB/s) | ~63 GB |
| Storage, binary (2 B cow id + 4 B time + 12 B payload + 2 B RSSI/GW = 20 B) | 28.8 MB | **10.5 GB** |
| Storage, Postgres/TimescaleDB rows (~90 B incl. index) | ~130 MB | ~47 GB raw, **~5 GB compressed** (about 10×) |
| Daily per-cow summaries (rumination min, eating min, activity, alerts) | 1,000 rows | 365k rows (<100 MB) |

**PASS.** One small server (2 vCPU / 4 GB, 100 GB disk) handles it. Gateways must de-duplicate by (collar, sequence) and batch uploads (e.g. every 10 s), or the server sees 6–20× duplicates.

## Changes needed for v4.4 (from this test)
1. **Firmware: per-collar gravity calibration.** Keep a running 24 h mean of the gravity vector (RAM, 3 × int16). De-rotate the posture features to a reference frame before classification, and train the on-collar forest with randomly rotated and loosened mounts (±20° roll, ±10° pitch/yaw, ±15% gain). Without this, rumination recall falls to 39% across a herd. **Mechanical:** add a counterweight/"this side up" marking on the strap so the roll stays within ±20°.
2. **Firmware: random 0–10 s start offset** after every power-up or magnet reset (seed from the MAC). Confirm BLE advDelay 0–10 ms is enabled. Keep 10 s adverts and the per-minute payload.
3. **Firmware (only if cows graze up to 500 m): store-and-forward.** Keep a RAM ring buffer of minute records (24 h = 17 KB). Send the backlog in extended adverts or on a gateway-initiated connection when the collar is back in range. The alternative is 13–31 pasture gateway poles.
4. **Gateways:** for a stall-fed herd, 12 gateways on the barn ridge every 30 m (no more than 40 m apart) along a 28 m × 360 m barn. De-duplicate by (collar, sequence) and batch uploads.
5. **Bench T2 is decisive:** measure the PHY6252 deep-sleep current. At 50 µA, 0.2% of collars miss 12 months.
6. Field labels: collect a few days of labelled data (rumination, eating) from the Telangana herd to retrain the eating class, which is weak on the beef-grazing source data.

Scripts: `sim/herd_cls.py`, `sim/cowbhave_val.py`, `sim/radio.py`, `sim/battery.py`, `sim/plots.py`. Raw outputs: `sim/*.json`, `sim/herd_cls.csv`.
