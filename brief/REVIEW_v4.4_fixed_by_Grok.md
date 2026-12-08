# Smart Cow Collar v4.4 firmware — re-review of the fix round (`v4.4-fw-2`)

Reviewed: `cow-collar-v4.4-firmware.zip` (Drive id `1xOvb7oNdZtS4MO__w1Ems85FAWIX2-rb`) in the personal Drive folder "v4.4 MUSE". The same file that held the original firmware was updated in place.

- Created: 1 Dec 2026, 6:40 AM (America/Toronto)
- Last modified: 1 Dec 2026, 11:17 AM (America/Toronto)
- Size: 19.3 MB (was 3.4 MB). Private (`shared: false`), personal Drive only.
- Version string in the tree: `v4.4-fw-2` (`src/collar.h`). Package dates inside the zip are 1 Dec 2026, about 10:09–10:13 AM (America/Toronto).
- Box copy: `/workspace/muse/v4.4-fw-fixed/` (original left untouched in `/workspace/muse/v4.4-fw/`).
- Review date: 1 Dec 2026, 11:37 PM (America/Toronto).

This is checked against the 10-point list in `/workspace/muse/v4.4-fw/MUSE_v4.4_firmware_fixes.txt` and the first review (`REVIEW_v4.4_firmware.md`). The classifier tests use the firmware's own `features.c` / `tree.c` / `classifier.c`, unmodified, with left-justified LIS2DW12 LP1 data shifted `>> 4` the way `dw12_read_fifo()` now does.

## Verdict: not ready for a field trial. Ready for a bench trial once a Keil `.hex` exists

The three critical defects from the first review are fixed in code. All 12 host tests pass, including a test that fails without the `>> 4` shift. On the 1,000 virtual cows, with the 24 h gravity mean already in place (as it would be after a day on the animal), rumination recall is **90.8% herd mean and 84.1% at the 5th percentile**, which meets the ≥85% / ≥75% bar. Estimated average current is about **17 µA** (range about 15–25 µA), under the ≤35 µA target, but that is still an estimate.

It is not ready for a field trial against the full acceptance list, because:

1. **No Keil build log, `.hex` or map file** is in the zip (MUSE cannot build the target on their VM). Nothing here can be flashed.
2. **T2 has not been run.** The ≤35 µA figure and “no LED current between blinks” still need a bench measurement.
3. **Company ID is still `0xFFFF` (test-only).** A registered ID is required before field use.
4. **The first day after a fresh boot misses the rumination bar.** The 24 h mean starts at `(0, 0, 1000)` mg and has a time-constant of about 22.7 h. On a cold start, 300 virtual cows with realistic mounts get 46% rumination recall and 0% for the worst 5%. Either seed a neck-mount default (for example G24_C) or do not score the first 24 h.

After a successful T2 and a 24 h wear-in, the 1,000-cow rumination targets are met in simulation. Eating is still the weak class (63%). Transfer to the 21 held-out CowBhave cows is improved but still poor (43% accuracy, 25% rumination).

## 1. The 10-point fix list

| # | Item | Result | Evidence |
|---|---|---|---|
| 1 | DW12 `>> 4` scaling | **PASS** | `dw12.c:104-106` arithmetic `rx >> 4` on each axis. `DW12_LSB_MG_X1000` stays 977. `prep_host_data.py` and `hal_stub.c` now emit left-justified raw. `host/test_shift.c` PASSes and classifies cow2 window 752 as walking without the shift, rumination with it. Independent rerun: seeded + shift → 89.3% / 93.2% rumination; same data with no shift → 28.1% / 0% |
| 2 | LED active-low | **PASS** | `hal_gpio_fast.c:68-79`: `hal_led_on()` = P18 LOW, `hal_led_off()` = P18 HIGH, retention-registered at init (`:59-65`). The `HAL_LED_ACTIVE_HIGH` define is gone. Off = HIGH (both ends at VDD), not high-Z; that is correct and draws ~0 current. T11 must still confirm this on the bench |
| 3 | 24 h gravity de-rotation + retrained model | **PASS after 24 h; PARTIAL at first boot** | 24 h Q8 EMA (`features.c`, `GRAV_MEAN_SHIFT` 13, tau ≈ 22.7 h) plus a subsampled median; Rodrigues de-rotation onto G24_C `(-68, 709, 449)` mg (`collar_cal.h`). Quiet-minute EMA deleted. Tree retrained (`gen_tree_s.py`) on orig + 8 augmented mounts/cow (roll ±20°, pitch/yaw ±10°, gain ±15%, bias ±20 mg): one depth-6 tree, 75 nodes, class_weight='balanced'. Still a single tree, not the 10-tree forest in the spec (MUSE chose it because it won on their target metrics). On the 1,000-cow set with the mean seeded (after a day): rumination 90.8% mean / 84.1% p5 — **targets met**. Cold start: 46% / 0% p5 — **targets missed**. MUSE's own rotated LOCO (0.830 / 0.642) also missed; that is a different, harder protocol on 6 cows |
| 4 | FIFO stall drain + watchdog | **PASS** | `app_main.c:386-403` `collar_fifo_drain()` retries a failed burst once and kicks the WDT only on a successful drain. The 10 s tick drains if FIFO ≥ 31 or no event for 5 s (`:433`). `hal_phy6252.c:400-407` starts `WDG_8S` only after the start-up sample, so an 8 s WDT cannot fire during a 0–10 s delay. Documented caveat: a mid-burst abort can duplicate or drop a few samples |
| 5 | Random 0–10 s start delay, then one guard sample, then advertising | **PASS, with a new bug** | `start_delay.c`: FNV-1a of BD_ADDR + boot count, `% 10001` → 0–10000 ms. `app_main.c:537` sets `hal_adv_enable(0)` before `hal_gap_start()`; `COLLAR_EVT_START` takes a guard sample and only then enables the radio, the tick and the WDT (`:249-275, 341-345`). **New bug:** `collar_refresh_adv()` in Init stamps `s_last_radio_ms` (`:148, 535-539`) even though advertising is off. If the delay is 0–~105 ms, the first sample finishes inside the 150 ms “ignore after TX” window and is dropped, and advertising starts in the default NORMAL state with the flash latch still clear. About 1% of boots |
| 6 | Rare flash writes, boot counter, no sequence rollback | **PASS, with a residual** | Record v3 (`flash_store.c`). `flash_store_should_save()` is true only on boot_count change, low-battery change, mean/median move > 20 mg, or every 256 minutes — no per-minute write (`:128-155`). Boot does `sequence += 1440` and `boot_count++` (`app_main.c:497-500`). SDK SNV GC is automatic and cannot be chunked to ≤2 ms; the mitigation is rare writes plus the 3.33 V latch. **Residual:** the +1440 jump only covers a 256-minute unsaved gap. If the cell stays below 3.33 V (flash latch clear) for more than 24 h and then resets, the advertised sequence rolls back. Loader rejects v1/v2 records (expected on a first production flash) |
| 7 | Guard: post-TX sample, 2-sample downs, +30 mV flash hysteresis, factory cal | **PARTIAL** | 2 consecutive samples required to go down; flash latch sets at ≥3330 mV and clears at <3300 mV (`guard.c`, `collar.h:73-80`). Factory cal: UART0 P9/P10, 115200, 60 s window, `CAL` / `VER` / `?`, offset = 3300 − raw, clamped to ±300 mV (`factory_cal.c`, `app_main.c:293-331, 558-566`). CAL save deliberately bypasses the guard (documented: bench supply held at 3.30 V). **B7 still partial, as MUSE says:** no controller adv-end callback, so the 50 ms window was widened to 150 ms after the app's last radio call, not a true 100 ms after the advert |
| 8 | Fast I2C, unused GPIO pull-downs, INT1 not a wake source | **PASS in code; I2C rate unmeasured** | `hal_gpio_fast.c`: SCL/SDA direction set once, then direct `AP_GPIO` DDR/DR writes. `i2c_bb.c` splits fresh START (`hal_i2c_fast_reinit`) from repeated START. MUSE also found that the old `hal_gpio_pin_init(INPUT)` on an output pin returned `PPlus_ERR_INVALID_STATE` and did not change DDR — so the old release path would have wedged the bus on hardware; the fast path is a real correctness fix, not only a speedup. INT1 wake and IRQ are removed (`app_main.c:480-485`); `dw12_clear_ints()` still runs after init. Unused pins P0, P15, P20, P33, plus P32/P34 when not fitted, are inputs with pull-down; P16/P17 (crystal) and P2/P3 (SWD) are left alone. `I2C_BB_HALF_US` is still 1 (theoretical ~500 kHz SCL). The ≥400 kHz effective rate is **unmeasured** until T2 |
| 9 | Build hygiene + deliver the Keil log, `.hex` and map | **PARTIAL** | `hal_flash_*` wrappers deleted. `sqrtf` / `atan2f` used (`features.c:522, 561`); Cortex-M0 objects now import only those, not soft-double. `collar.h:23` comment corrected (“DIFFERENT numbers”). Company ID left as `0xFFFF` on purpose (test-only; do not invent an ID). **No Keil log, `.hex` or map file in the zip** |
| 10 | Optional 24 h store-and-forward | **DEFERRED** | Not implemented. MUSE's reason: no reserved flash region, and it would need a connectable / scan-response role. Revisit if cows graze far from the barn |

## 2. Diff against the previous firmware

Almost every portable source changed. New files: `hal_gpio_fast.c/.h`, `start_delay.c/.h`, `factory_cal.c/.h`, `collar_cal.h`. `payload.c` and `dsp_coeffs.h` are unchanged. Host additions: `test_shift`, `test_hal`, `test_flash_store`, `test_start_delay`, `test_factory_cal`, `test_rotation`, `eval_rotated.py`, rotated data `data_rot0–4/`, and pre-built host test binaries plus logs. No target binary.

Notable behaviour changes: left-justified host `.bin` files; flash record v3 (v1/v2 rejected); default gravity still `(0, 0, 1000)` until the mean converges; advertising delayed until the first guard sample; UART0 open for 60 s after boot; INT1 no longer wakes the MCU.

## 3. New or remaining bugs

| ID | Sev | File:line | Issue |
|---|---|---|---|
| N1 | MED | `app_main.c:148, 535-539, 286-287, 341-345` | Start delays of 0–~105 ms drop the first guard sample (see item 5). Advertising then starts in default NORMAL with the flash latch clear. Clear `s_last_radio_ms` before the first sample, or do not stamp it when advertising is off, or use a minimum delay of ~200 ms |
| N2 | MED | `app_main.c:489-497`, `guard` flash latch | Sequence can still roll back if the collar stays below 3.33 V for more than 24 h without a flash save, then resets. Persist a larger boot jump, or always add 1440 on top of the last *advertised* sequence held in RAM with a bigger cap |
| N3 | MED | `features.c` default mean, `flash_store.c:64` | First-boot gravity `(0, 0, 1000)` is a poor neck-mount prior (G24_C is mostly +Y). Seed the default with G24_C, or do not score the first 24 h |
| N4 | LOW | `app_main.c:595-600` | After the 60 s cal window, `hal_factory_uart_deinit()` does not pull P9/P10 down. They may float in sleep. Re-apply pull-downs when UART is finished |
| N5 | LOW | `dw12` retry in `app_main.c:394-396` | A mid-burst I2C abort can duplicate or drop samples (documented). Acceptable if T5 shows windows still complete |
| — | OPEN | — | Company ID `0xFFFF`; no `.hex`/map; I2C rate and sleep current unmeasured; eating class is weak (63%); CowBhave transfer is poor |

## 4. Builds

- **Host: PASS.** `cd host && make run` (gcc + make already on the box). All 12 tests and the syntax-check exit 0. In-sample C tree: accuracy 0.894, macro F1 0.892, rumination 0.932. Unrotated LOCO on C features: 0.803 / 0.788 / 0.792 (vs orig-only sim 0.788 / 0.770 / 0.805).
- **Target: still no Keil or Phyplus SDK, and no `.hex`.** The portable sources and the target-only files (`app_main.c`, `hal_phy6252.c`) all compile with `arm-none-eabi-gcc -mcpu=cortex-m0 -Os` against the stub SDK headers. Text sizes: features 4.6 KB (was 3.0), tree 1.1 KB (was 0.7), app_main 1.8 KB, hal_phy6252 1.4 KB, the rest under 0.8 KB each. Undefined float symbols are only `sqrtf` and `atan2f` (the previous soft-double imports are gone). This is not a substitute for a Keil link against the real SDK.

## 5. Test matrix — before vs after

The “after” numbers use this firmware's own classifier, left-justified raw, `>> 4`. “Seeded / auto” means the 24 h gravity mean (and the median) is set from the stream, as after a day on the animal. “Cold” means the shipped default `(0, 0, 1000)` mg.

| Data | Condition | Before (v4.4-fw-1) | After (v4.4-fw-2) |
|---|---|---|---|
| 6 Zenodo cows (training cows) | correct chip format, seeded | n/a (seeded, but no shift: would have been 27% / 0%) | **acc 0.893, rumination 0.932** |
| same | correct chip format, auto mean | — | same 0.893 / 0.932 |
| same | correct format, cold start | — | 0.783 / **0.579** |
| same | no `>> 4` (control) | 0.274 / 0.000 | 0.281 / 0.000 (shift still required; the control still fails) |
| same, 20 random mounts/cow | auto mean | 0.680 / 0.214 (p5 rum 0) | 0.885 / 0.748 (p5 rum 0.14, driven by cow1, which has almost no rumination labels; cows 2–4: rumination mean 0.945, p5 0.839) |
| 1,000 virtual cows, training-like mounts | auto mean | 0.912 (p5 0.867) / rumination 0.937 (p5 0.875) | 0.806 (p5 0.742) / rumination **0.917 (p5 0.856)** — unrotated accuracy is down because the tree is now balanced and mount-augmented; eating is the weak class (0.633, was 0.908) |
| 1,000 virtual cows, realistic rotation | auto mean (after 24 h) | 0.619 (p5 0.389, worst 0.20) / rumination **0.237 (p5 0.000)**; 76% of cows below 50% rumination | **0.789 (p5 0.710, worst 0.573) / rumination 0.908 (p5 0.841)**; mean of the worst 5% of cows 0.758; only 0.7% of cows below 75% rumination. **Targets met.** Rumination-time error median 9%, p95 30% |
| 300 virtual cows, realistic rotation | cold start | (was effectively this: 0.619 / 0.237) | 0.653 (p5 0.432) / rumination **0.460 (p5 0.000)** — first day still fails the bar |
| 21 real CowBhave cows (held out, 32,218 windows) | auto mean | 0.244 / 0.004 | 0.426 / 0.251 (worst cow acc 0.26, worst rumination 0.06). Better, but the shipped tree still does not transfer to this farm and tag |

Acceptance line from the fix list, on the 1,000-virtual-cow set, after 24 h: **PASS** (rumination 90.8% / 84.1%). First-boot and CowBhave are outside that line and do not pass.

## 6. Average current (from the code's timing; T2 must measure)

| Item | µA |
|---|---|
| PHY6252 deep sleep (est.) | 3.0 |
| LIS2DW12 LP1 12.5 Hz | 1.0 |
| FIFO wake + burst every 2.48 s | 5.5 at 400 kHz / **7.3 at a likely 3.5 µs/bit** / 15.6 if WaitUs is loose |
| Window features + tree every 10 s | 0.7 |
| Guard every 10 s | 0.7 |
| Adverts, 3 ch every 10 s | 4.4 |
| Minute work (rare SNV) | 0.04 |
| LED 2 ms/min, now correctly off between blinks | 0.06 |
| INT1 MCU wakes | 0 (removed) |
| **Total** | **about 15 / 17 / 25 µA** vs the ≤35 µA target. About 9–15 yr life on 2.04 Ah usable, if T2 agrees |
| Previous as-shipped, with the LED polarity bug | +about 1,700 µA → about 0.13 yr |

The LED polarity bug is gone in code. The I2C path should be faster than last time (no `pin_init` per edge). UART0 is on for only 60 s after boot, which is negligible in the average. None of this is a bench result.

## 7. Files

- Firmware zip (personal, private): https://drive.google.com/file/d/1xOvb7oNdZtS4MO__w1Ems85FAWIX2-rb/view
- Box: `/workspace/muse/v4.4-fw-fixed/REVIEW_v4.4_fixed.md`, `/workspace/muse/v4.4-fw-fixed/MUSE_v4.4_firmware_fixes_round2.txt`
- Rerun: `rerun/fw_stream.c`, `rerun/rerun.py`, `rerun/rerun_results.json`, `rerun/B_1000cows.csv`, `rerun/A_rotated_mounts.csv`, `rerun/C_cowbhave_percow.csv`, `rerun/current_est.py`
- Cortex-M0 objects: `armobj/`

Every current, I2C-rate and ADC-path number not measured on hardware is an estimate.
