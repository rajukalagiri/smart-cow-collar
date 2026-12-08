# Smart Cow Collar v4.4 firmware review

Reviewed: `cow-collar-v4.4-firmware.zip` from the personal Drive folder "v4.4 MUSE". Review date: 1 Dec 2026.
Box copy: `/workspace/muse/v4.4-fw/` (source in `src/v4.4-firmware/`, test harness and results in `rerun/`).

## Verdict: FAIL. Not ready to flash on collars

The code is clean and well structured. The guard state machine, the payload and the DW12 register values match the v4.4 spec, and every host test passes. But three defects would sink a field trial:

1. **The accelerometer data is 16× too large on real hardware.** The LIS2DW12 returns 12-bit LP1 data left-justified in 16 bits, so the value must be shifted right by 4 before it is multiplied by 0.976 mg. The firmware skips the shift. All host tests feed already-shifted counts, so they cannot catch this. Running the firmware's own classifier on real-register-format data gives **27% accuracy and 0% rumination**.
2. **The LED is wired active-low but driven active-high.** D1's anode is on VDD and its cathode goes through R4 to P18. The firmware's "LED off" state drives P18 low, which lights the LED: about 1.7 mA continuously while awake. That would drain the cell in about 7 weeks instead of more than 7 years.
3. **None of the 1,000-cow recommendations are implemented.** There is no gravity de-rotation, no rotated-mount training and no random start delay. The firmware's own tree reaches 91% on cows mounted exactly like the training cows, but only 62% across a herd with realistic collar rotation (rumination 24%, and 0% for the worst 5% of cows). On the 21 real CowBhave cows it gets 24%.

## 1. v4.4 change list, item by item

| # | Item | Result | Where / note |
|---|---|---|---|
| a1 | 2N7002 reed reset: firmware side (DW12 soft-reset first, 0.5 s INT1 blank, clear WAKE_UP_SRC/ALL_INT_SRC, CRC-checked store) | **PASS** | dw12.c:30-46, app_main.c:262, 186-189, flash_store.c:53-55 |
| a2 | Radio-off guard <3.05 V, resume ≥3.10 V, 60 s re-check, low-battery flag <3.30 V | **PASS (logic)**, weak inputs | guard.c:25-75. Each state change rests on a single sample. The "after TX" filter uses the app's last radio call, not the controller's real TX. There is no way to write the per-unit calibration offset (see B7, B8, B9) |
| a3 | Flash only at ≥3.30 V | **PASS** for gating, **FAIL** for the spec's write rules | guard.c:81, app_main.c:163-164. The spec asks for rare writes in ≤2 ms chunks with ≥50 ms sleep between them. The firmware does an unchunked SNV write every minute (B6) |
| a4 | VBAT_ADC: P31 low, 45 ms sleep (not a busy-wait) with retention, attenuated range, then P31 high-Z | **PASS** | app_main.c:106-143, hal_phy6252.c:115-149 (`is_high_resolution=0`). ADC flow marked UNVERIFIED by the author: bench check |
| a5 | LIS2DW12 INT1→P7 wake 62.5 mg / 41 s, continuous sampling kept | **PARTIAL** | Registers are correct (dw12.h:55-60: CTRL4 0x20, WK_THS 2, SLEEP_DUR 1) and classification is never gated on INT1 (PASS). But SLEEP_ON (WAKE_UP_THS bit 6) is 0, so the 41 s duration has no effect. INT1 is enabled as a wake source and IRQ (app_main.c:244, 246), and every edge is then thrown away (312-316): a wasted wake, and the "alive" flag is never used |
| a6 | 12.5 Hz default, 25 Hz option | **PASS** | dw12.h:49-53 (0x20 / 0x30) |
| a7 | Activity byte in 4 mg steps | **PASS** for format, value wrong | payload.c:37. Reads 16× high on hardware because of B1 |
| a8 | 12-byte payload, unchanged layout | **PASS** | payload.c:22-41, advert 19 B, MSD length 0x0F correct. Temperature uses OUT_T (26h, 8-bit) rather than 0Dh/0Eh: the same whole °C, acceptable. Company ID 0xFFFF is test-only (payload.c:50-51) |
| a9 | FIFO burst bit-bang at ≥400 kHz effective (spec §3) | **likely FAIL** | i2c_bb.c re-initialises the pin (`hal_gpio_pin_init`) on every SCL/SDA edge and uses `WaitUs(1)`. Estimate 100–150 kHz. Measure in T2 |
| a10 | On-collar 10-tree depth-6 forest | **DEVIATION** | A single depth-6 tree ships (41 nodes, tree.c) |
| a11 | Single LED blink ≤2 ms | **FAIL** | Polarity is inverted, so the LED is on continuously (B2) |

## 2. 1,000-cow test recommendations

| Recommendation | Result | Note |
|---|---|---|
| 24 h gravity-direction de-rotation of posture features | **FAIL**, not implemented | features.c uses raw `gnorm_x/y/z`. The root splits of the tree are gnorm thresholds (tree.c:6, 7, 17, 31, 32) |
| Model trained on rotated mounts | **FAIL** | gen_tree.py:52-67 trains on the 6 cows as recorded, with no augmentation |
| Random 0–10 s advert start delay after power-up / reset | **FAIL** | app_main.c:282-283 starts advertising immediately in `collar_Init` |
| Advert jitter on | **PASS** (by default) | The BLE controller's advDelay is mandatory and not disabled. Confirm with a sniffer |
| 10 s adverts with a per-minute payload | **PASS** | app_main.c:271, 155 |
| Optional 24 h store-and-forward | Not implemented (optional) | No ring buffer and no scan response or connection path |

## 3. Bugs (by severity)

| ID | Sev | File:line | Bug | Fix |
|---|---|---|---|---|
| B1 | **CRITICAL** | dw12.c:89-96, features.c:34-39, classifier.c:65-69, collar.h:43 | LP1 data is 12-bit left-justified (ST driver: `lis2dw12_from_fs2_lp1_to_mg = (lsb >> 4) * 0.976`). The firmware multiplies raw by 0.977 without `>> 4`, so 1 g reads as about 16 g. Host data is generated already right-justified (host/prep_host_data.py:42, 58), so every host test passes | In `dw12_read_fifo`, store `(int16_t)raw >> 4` (arithmetic shift). Add a host test that feeds left-justified raw (×16) through `dw12_read_fifo` → classifier |
| B2 | **CRITICAL** | hal_phy6252.c:33, 49-69 | `HAL_LED_ACTIVE_HIGH 1`. The netlist has D1 anode on /VDD and cathode → R4 1k → P18 (v4.3 netlist, nets /LED_R_K and /VDD), so the LED is active-low. "Off" lights the LED: about 1.7 mA → about 0.13 yr of life | Set `HAL_LED_ACTIVE_HIGH 0`, and leave P18 as an input (high-Z) when off, retained in sleep |
| B3 | **HIGH** | app_main.c:173-175, hal_phy6252.c:172-190 | INT2 (FIFO threshold) is a level that stays high while FIFO ≥ FTH, but wake is on the rising edge only. If one I2C read fails, or an edge is missed, INT2 stays high forever: no more FIFO events, classification stops, and the collar keeps advertising a frozen payload | In the 10 s tick, read FIFO_SAMPLES and drain whenever there are ≥31 samples or no FIFO event for >5 s. Retry a failed burst once |
| B4 | **HIGH** | (none: no `wdt` anywhere) | No watchdog | Enable the PHY6252 WDT (about 4–8 s), fed from the tick only when FIFO events are progressing |
| B5 | **HIGH** | app_main.c:267-285 | No random start delay. After a herd-wide reset, such as a magnet sweep or a cold brown-out, collars restart in lockstep. Advertising also starts before any battery sample | Wait 0–10 s (from the TRNG or a hashed MAC), take a guard sample, then enable advertising |
| B6 | MED | app_main.c:157-164, flash_store.c:83 | SNV write every minute (spec: "write rarely … ≤2 ms chunks"). OSAL SNV/FS compaction does sector erases inline (tens of ms, unchunked). If the SDK's FS needs an explicit garbage collect, saves will start failing silently once the area fills (verify in the SDK fs.c) | Save only on a change of state: the reference moving by >20 mg, a low-battery flag change, or every 256 sequence steps. Write a boot-count instead of every sequence number |
| B7 | MED | app_main.c:93, 130-131 | `tx_recent` measures from the app's last radio API call, not from the controller's real TX every 10 s. Guard samples can land right after a TX while the rail is still recovering | Sample just after a TX: use the controller's adv-end callback, or schedule the guard sample 100 ms after the advert event |
| B8 | MED | guard.c:48-70 | Each transition rests on one sample, and LOW↔NORMAL has no hysteresis at 3.30 V. One bad reading turns the radio off for ≥60 s, and the flash permission can flap | Require 2–3 consecutive samples to go down, and add +30 mV hysteresis for flash |
| B9 | MED | guard.c:13-15, flash_store.c:36-42 | The spec calls for a per-unit 3.30 V calibration offset, but nothing ever writes it (it is always 0). Divider ±0.5% plus uncalibrated ADC gain gives an estimated ±50–150 mV on the thresholds | Add a factory-cal path: a UART command or a magnet sequence at a 3.30 V bench supply, stored in SNV |
| B10 | MED | app_main.c:154, 163 | `sequence` increments in RAM but is saved only in NORMAL state. After a reset while LOW, the sequence rolls back and the server sees duplicate numbers | Persist a boot counter and send it in the payload, or jump the sequence by +1,440 on boot |
| B11 | MED | classifier.c:153-162 | The standing-reference EMA updates in "resting" minutes. Resting includes lying, so the reference drifts toward the lying posture, which the code comment itself warns against | Replace it with the 24 h gravity mean (recommendation 1), or require standing posture and vedba below threshold for ≥10 min |
| B12 | MED | app_main.c:237-239 | Unused GPIOs (P0, P15, P16, P17, P20, P33, and P32/P34 when not fitted) are never configured, so they may float in sleep | Set them as inputs with pull-down, or as outputs low, in `collar_Init` |
| B13 | LOW | hal_phy6252.c:330-345 | Defines `hal_flash_read/write/erase_sector`, the same names as the SDK's flash.h. The Keil link will fail with duplicate symbols (L6200E). They are unused | Delete them, or rename them to `collar_flash_*` |
| B14 | LOW | hal_phy6252.c:46 | `hal_now_ms` = `uint32 tick × 625/1000` jumps back every about 31 days, at the tick wrap, not at 2^32 ms. Current comparisons survive it, but this is fragile | Keep an extended 64-bit ms clock, or compare tick differences |
| B15 | LOW | features.c:274, 300 | `sqrt`/`atan2` in double on a Cortex-M0 pull in soft-double libm (about 5–8 KB, a few ms per window) | Use `sqrtf`/`atan2f` or the existing `isqrt64` with a CORDIC/table atan |
| B16 | LOW | collar.h:23 | The comment says the SDK pin enum "uses the same numbers", then gives GPIO_P11 = 7. The code maps correctly via `collar_gpio_pin()` | Fix the comment; bench-check the enum against the SDK gpio.h |
| B17 | LOW | collar.h:73, payload.c:50 | Company ID 0xFFFF is test-only | Use the registered ID, or a 16-bit service-data UUID, before field use |
| — | OK | — | Endianness (LE throughout), int64 products, payload saturation, bounded I2C clock-stretch (1 ms), bounded ADC wait (5 ms), sequence wrap (uint16, 45 days, fine), timer re-arm drift (harmless: minute boundaries come from the sample clock) | — |

## 4. Build and tests

- **Host build: PASS** (`make run` with gcc, after installing make on the box). All 6 host tests and the syntax check pass. C features match the sim: in-sample accuracy 0.895, macro F1 0.877, rumination recall 0.891. Leave-one-cow-out on the C features: 0.820 / 0.788 / 0.778.
- **Target build: not possible here.** The Phyplus PHY6252 SDK and Keil are not on the box and no binary ships. The portable sources do compile with `arm-none-eabi-gcc -mcpu=cortex-m0 -Os`: features 3.0 KB, tree 0.7, classifier 0.9, i2c 0.7, the rest under 0.5 KB each, plus 1.8 KB of classifier RAM. One possible GCC route, not tried: the community PHY62x2 GCC SDK (pvvx/THB2).

**Rerun of the firmware's own C classifier** (features.c, tree.c and classifier.c, unchanged; harness `rerun/fw_stream.c`):

| Data | Condition | Accuracy | Rumination recall | Note |
|---|---|---|---|---|
| 6 real Zenodo 5849025 cows | host data (already shifted) | 0.895 | 0.891 | in-sample: these are the training cows |
| same | **real LIS2DW12 register format (B1)** | **0.274** | **0.000** | walking 97%, resting 4%: everything looks like motion |
| same | 20 random collar mounts per cow (roll σ20°, pitch/yaw σ10°) | 0.680 (worst 5% 0.13) | 0.214 (worst 5% 0) | roll >20°: rumination 3% |
| 1,000 virtual cows (real 60 s bouts, Telangana budget) | mounted exactly like the training cows | 0.912 (worst 5% 0.867) | 0.937 (worst 5% 0.875) | rumination-time error median 3.9%, p95 14% |
| 1,000 virtual cows | **realistic mount spread** | **0.619** (worst 5% 0.389, worst 0.20) | **0.237** (worst 5% 0.0) | 76% of cows <50% rumination recall; rumination-time error median 92% |
| 300 virtual cows | mount spread + gravity de-rotation only (shipped tree) | 0.641 | 0.191 | de-rotation alone does not rescue the shipped tree: retraining on rotated mounts is needed too |
| 21 real CowBhave cows (Zenodo 6784671, held out, 32,218 windows) | as-is | 0.244 (per cow 0.07–0.57) | 0.004 | eating 17%; 36% of rumination called resting |
| same | gravity de-rotated | 0.342 | 0.027 | for reference: the 1,000-cow study reached 81% / 87% retrained on the same features |

## 5. Average current from the code's duty cycle (estimates; T2 must measure)

| Item | µA |
|---|---|
| PHY6252 deep sleep (est.) | 3.0 |
| LIS2DW12 LP1 12.5 Hz | 1.0 |
| FIFO wake + 191-byte bit-bang burst every 2.48 s | 5.7 at 400 kHz / **15.8 at about 125 kHz (likely)** / 28.7 at 67 kHz |
| Window features + tree every 10 s | 0.8 |
| Guard (2 wakes + ADC every 10 s; divider 45 ms) | 0.7 |
| Adverts, 3 ch every 10 s | 4.4 |
| Minute work + SNV write | 0.1 |
| INT1 wakes thrown away | about 0.7 |
| **Total, as designed** | **16 µA (fast I2C) / about 27 µA (likely) / 39 µA (slow)**, against the ≤35 µA target. About 7–9 yr life |
| **As shipped, with the LED polarity bug** | **+about 1,700 µA (at least while awake) → about 0.13 yr** |

## 6. Fix list for MUSE (paste as-is)

MUSE, please fix the v4.4 firmware in this order and send it back with host tests that cover each fix:

1. **DW12 scaling (critical).** In `dw12_read_fifo()` (dw12.c:89-96), shift each axis right by 4 (12-bit LP1, left-justified; ST driver: `(lsb >> 4) * 0.976`). Keep `DW12_LSB_MG_X1000 = 977` for the shifted value. Change `host/prep_host_data.py` and `hal_stub.c` so the fake DW12 returns left-justified raw (×16), and add a test that fails without the shift.
2. **LED polarity (critical).** D1 anode is on VDD and the cathode goes through R4 to P18, so the LED is active-low. Set `HAL_LED_ACTIVE_HIGH 0`. Make "off" = P18 high or high-Z, and keep it in retention during sleep. T2 must show no LED current between blinks.
3. **Orientation robustness (critical for herd use).** Add a 24 h running gravity mean (3 × int32 in RAM). De-rotate each window's mean gravity into the reference frame before computing `gnorm_*` and `tilt_deg`. Retrain the tree, or the 10-tree depth-6 forest the spec asks for, on mount-augmented data: roll ±20°, pitch and yaw ±10°, gain ±15%, bias ±20 mg. Replace the resting-minute reference EMA (classifier.c:153-162) with this mean. Target: ≥85% rumination recall for the herd mean, ≥75% for the worst 5%, on the 1,000-virtual-cow set.
4. **FIFO stall and watchdog.** In the 10 s tick, read FIFO_SAMPLES and drain it if there are ≥31 samples or no FIFO event for 5 s. Retry a failed burst once. Enable the PHY6252 watchdog (4–8 s), fed only while windows are being completed.
5. **Start-up.** Wait a random 0–10 s after reset (TRNG or MAC hash), take one guard sample, and only then enable advertising.
6. **Flash.** Stop the per-minute SNV write. Save only when the reference moves >20 mg, the low-battery flag changes, or every 256 minutes. Persist a boot counter so the sequence never rolls back after a reset. Confirm whether the SDK's FS needs an explicit garbage collect, and do it in ≤2 ms chunks at ≥3.30 V.
7. **Guard robustness.** Sample about 100 ms after an advert (controller callback), not "50 ms after the app touched the radio". Require 2–3 consecutive samples before changing state, and add +30 mV hysteresis on the 3.30 V flash gate. Add the factory calibration-offset write path (UART or magnet sequence at a 3.30 V supply).
8. **Power.** Set the bit-bang SCL/SDA direction once and toggle with direct register writes, without `hal_gpio_pin_init` per edge. Hit ≥400 kHz effective and report the FIFO burst time in T2. Remove INT1 as a wake source and IRQ while it is unused, or put it to use as the motion/"alive" bit. Configure all unused GPIOs with pull-down.
9. **Build hygiene.** Delete the unused `hal_flash_read/write/erase_sector` wrappers (hal_phy6252.c:330-345), which duplicate SDK symbols. Use `sqrtf`/`atan2f`. Fix the collar.h:23 comment. Replace company ID 0xFFFF before field use. Send the Keil build log, the .hex and the map file.
10. **Optional.** A 24 h store-and-forward ring (1,440 × 12 B in flash, written in chunks, only at ≥3.30 V) with a scan-response or connectable download.

## 7. Files

- `rerun/fw_stream.c`: harness that runs the unmodified firmware classifier on any stream (shift 0 or 4).
- `rerun/rerun.py`, `rerun_results.json`, `B_1000cows.csv`, `A_rotated_mounts.csv`, `C_cowbhave_percow.csv`.
- `rerun/rerun_cal.py`, `rerun_cal.json`: the gravity de-rotation check.
- `rerun/current_est.py`: the current estimate.
- `armobj/`: Cortex-M0 object files for the portable sources (size check).

Every number not measured on hardware is an estimate. The ADC flow, the GPIO enum mapping, the systick rate and the LED or adv-interval SDK calls are marked UNVERIFIED in the source and need the T2 and T5 bench tests.
