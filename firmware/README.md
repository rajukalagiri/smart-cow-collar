# Smart Cow Collar v4.4 — firmware (platform half)

Firmware for the v4.4 collar (Ai-Thinker PB-03F = Phyplus PHY6252,
BLE 5, 256 KB flash, 64 KB SRAM). **Firmware only — no hardware exists,
nothing is ordered, paid, or published. No binary is delivered** (see
"Build" below: there is no Keil / ARM toolchain on this VM).

**Version: `v4.5-fw-2`** — second fix round of v4.5 (reviewer's
round-4 list, `../brief/ROUND4_FIX_LIST.md`, verified 2026-12-04:
R1 BLOCKER, R2, R3, R4, R5a/b/c). v4.5 is a complete copy of
v4.4 (frozen at fw-4, the Drive version); the FIX_LOG below covers
the v4.5-fw-2 round only (R1–R5), what changed (file:line), and
how it is tested. The earlier FIX_LOGs (fw-1, fw-2, fw-3, fw-4)
are kept below as the parent history. Two of the review's targets
are **not met** (see "Measured numbers") — reported honestly, not
hidden.

## What it does

Every 10 s the LIS2DW12 accelerometer's FIFO watermark (INT2) wakes
the collar; a burst bit-bang I2C read pulls up to 31 samples into the
fixed-point DSP (streaming band-pass filters + band fractions + peak
counts), a depth-6 decision tree classifies the 10 s window as
walking / eating / rumination / resting, and six windows accumulate
into one minute summary. Once a minute the collar advertises the
12-byte payload (class seconds, posture, activity, temperature,
battery, sequence) as a non-connectable BLE broadcaster, every 10 s,
with its fixed per-device collar ID (2 bytes, little-endian, set at
the factory — see FIX_LOG fw-4 below) in the manufacturer data before
the payload,
so the advert is 21 bytes. A battery guard watches the resting VBAT, flags low battery below
3.30 V, forbids flash writes there, and turns the radio off below
3.05 V (resume above 3.10 V, re-check every 60 s). It samples VBAT
in a window — three sub-samples 3 s apart, judged by median — so a
single post-TX dip cannot flip it, and the TPS3839 supervisor
(Safer) is the primary brown-out detector with the ADC as slow
confirmation. Flash saves are pre-checked (free space + a fresh
VBAT sample) and deferred, never lost, when the rail is unhealthy
or a write would trigger inline garbage collection. The gravity
reference is a 24 h running mean (de-rotation anchor) plus a slowly
tracked median (tilt reference), both persisted in flash and both
seeded with G24_C — the collar is mount-robust (see fix #3).

## Layout

```
src/
  collar.h            shared config + pin map (pin map: do not edit)
  collar_cal.h        GENERATED canonical constants (G24_C, from gen_tree_s.py)
  collar_features.h   feature pipeline API
  features.c          fixed-point DSP + gravity mean/median (fix #3)
  dsp_coeffs.h        generated Q14 coefficients
  tree.h / tree.c     GENERATED depth-6 tree, variant S (gen_tree_s.py)
  hal_phy6252.h/.c    THE ONLY file that calls the Phyplus SDK
  hal_gpio_fast.h/.c  GPIO-only fast path: LED (active-low), I2C pins,
                      unused-pin pull-downs (fix #2, #8)
  i2c_bb.h/.c         bit-banged I2C master (SDK i2c_io.c is broken)
  dw12.h/.c           LIS2DW12 driver (exact v4.4 register table)
  guard.h/.c          battery guard state machine (pure logic)
  payload.h/.c        12-byte payload + 21-byte advert (pure functions)
  classifier.h/.c     window accumulation + per-minute aggregation
  collar_events.h     OSAL event-bit assignments (shared with the host harness)
  flash_store.h/.c    SNV persistence v3: cal offset, sequence, boot
                      counter, gravity mean + median, low-battery flag
                      (+ pre-write free-space / fresh-VBAT checks, fw-3)
  start_delay.h/.c    random 0-10 s start delay (MAC hash, fix #5)
  factory_cal.h/.c    bench CAL/VER/? parser + offset math (fix #7)
  app_main.c          OSAL task wiring it all together
host/
  Makefile            host tests + syntax-check (+ LOCO check)
  eval_rotated.py     model selection: rotated-mount LOCO evaluation
  rot_utils.py        mount model + de-rotation (shared with the eval)
  gen_tree_s.py       retrains the shipped tree (variant S)
  prep_host_data.py   builds .bin/.ref/.med/.kept.txt/expected.csv (orig)
  prep_host_data_s.py regenerates expected.csv/.med/.ref (variant S)
  prep_host_data_rotated.py  rotated test-mount data (data_rot0-4/)
  check_loco.py       LOCO on the C features vs the sim (same protocol)
  test_features.c     DSP host test (C vs sim features + tree)
  test_classifier.c   classifier end to end on sim data
  test_guard.c        guard state machine (Cheapest + Safer builds)
  test_payload.c      payload/advert byte-exact encoding
  test_dw12.c         dw12 + i2c_bb vs a mock DW12 slave
  test_hal.c          fast GPIO path, LED, unused pins, I2C release
                      (+ P31 high-Z + UART park-down, fw-3)
  test_flash_store.c  flash record v4 + save triggers (no per-min write)
                      (+ pre-write free-space / fresh-VBAT gates, fw-3)
  test_shift.c        B1 end to end (fails without the >>4 shift)
  test_start_delay.c  start-delay distribution (fix #5)
  test_factory_cal.c  CAL/VER/? parser + offset clamp (fix #7)
  test_rotation.c     de-rotation unit test (fix #3)
  test_app_main.c     app wiring end to end (Cheapest + Safer builds:
                      N1 first-sample, N2 boot jump, guard window,
                      P34 latch, P31 high-Z, flash deferral/retry)
                      — compiled twice, once per variant (fw-3)
  data/               orig streams + expected features (variant S)
  data_rot0-4/        rotated test mounts 0-4 (same mounts as the eval)
  stubs/hal_stub.*    GPIO mock + fake DW12 slave + RAM flash/SNV
  stubs/sdk/          HOST-ONLY stub SDK headers (syntax check only)
docs/
  BUILD.md            host build + Keil target build instructions
  FLASHING.md         SWD flashing via TC2030 (unverified on hardware)
  BENCH_TEST_PLAN.md  T1–T11 mapped to the v4.4 brief §8
  SDK_NOTES.md        every verified SDK/datasheet claim + unverified list
```

## The rules that matter most

- **Never gate on INT1.** Classification and FIFO reads run on every
  window whatever the accelerometer's wake/sleep state is. INT1 is
  REMOVED as a wake source and IRQ (fix #8) — the pin still toggles
  but nothing listens; liveness is proven by the advancing sequence
  + activity byte, not by a motion interrupt.
- **Pin-number trap.** `collar.h` PIN_* values are P-numbers (P11 =
  11); the SDK `gpio_pin_e` enum uses different values (GPIO_P11 = 7).
  Never pass a PIN_* value to an SDK call — everything goes through
  `collar_gpio_pin()` in `hal_phy6252.h`.
- **Guard samples the resting voltage.** It cannot see the in-pulse
  sag during a TX (sim §4.3). C8 + chunked writes narrow that exposure;
  they do not remove it. The guard is a last-resort protector, not an
  early warning — on the ER14505 curve the 3.30 V flag trips only after
  ~87% of usable capacity is spent.
- **Company ID 0xFFFF is TEST-ONLY.** Production needs a registered
  Bluetooth company ID. Do not ship 0xFFFF.
- **Gravity references are per-cow estimates, not constants.** The
  de-rotation anchor is the 24 h running mean; the tilt reference is
  a slowly tracked median. Both are persisted in flash and converge
  over the first day on a new collar (see "First-boot warm-up").
  The shipped G24_C and tree thresholds are starting points.
- **Per-herd re-fit required before production use.** LOCO per-fold
  rumination recall ranges 0.000–0.960 (cow1's 7 rumination windows
  are missed by every model; cow4 is the hard fold). The shipped
  thresholds are starting points, not constants.

## Measured numbers (host — nothing here is a bench result)

Shipped tree: variant S (SPLIT: mean anchor for de-rotation, median
for tilt, chew on collar-frame Z), single depth-6 tree,
class_weight='balanced', trained on orig + 8 augmented mounts/cow
(10,323 rows). Held-out numbers are LOCO; in-sample accuracy is NOT
a held-out number.

| Number | Where it was measured | Value |
|---|---|---|
| C-feature tree, in-sample (pooled tree) | host/test_features.c | acc 0.894, macro F1 0.892, rumination R 0.932 (sim features: 0.901 / 0.899 / 0.937) |
| C-feature tree, held-out LOCO, unrotated | host/check_loco.py on data/c_features.csv | acc 0.803, macro F1 0.788, rumination R 0.792 — vs sim on the SAME protocol (orig-only training): 0.788 / 0.770 / 0.805 |
| C-feature tree, held-out LOCO, rotated (mounts 0–4) | host/check_loco.py on c_features_rotated.csv | acc 0.802, macro F1 0.765, rumination R 0.796 — vs sim same protocol: 0.801 / 0.764 / 0.805 |
| Shipped tree, held-out (eval, orig+aug training) | host/eval_rotated.py | unrotated LOCO 0.817 / 0.776 / 0.851; rotated LOCO 0.808 / 0.764 / 0.830, worst 5% 0.642 |
| Cold-start day-1, shipped tree (fw-3, `--cold-anchor`) | host/eval_rotated.py, `cold_start_expand()` (24 h tiled EMA from the shipped default) | G24_C seed: rumination 0.479, worst 5% 0.002 (eligible 60); old (0,0,1000) seed: 0.336 / 0.002 — seed gains +0.143 rumination, day-1 worst-case still ~0 |
| Classifier improvement attempts (fw-3, all LOCO rotated) | host/eval_rotated.py | depth 7/leaf 10: 0.807 rum R / 0.532 worst 5%; depth 8/leaf 10: 0.819 / 0.597; depth 7/leaf 20: 0.797 / 0.516; S2 chew-de-rotated: 0.837 / 0.651 but acc 0.762 (−4.6 pts, NOT shipped); no class weights: 0.698 / 0.349; forest10 depth 7: 0.814 / 0.586; wider augmentation (×1.5, 16 aug): tree 0.762 / 0.407, forest10 0.838 / 0.548 — none beats the shipped tree overall |
| Grok protocol replicated on the 6 real cows (fw-3, `--protocol grok`) | host/eval_rotated.py | shipped tree: rumination 0.637, worst 5% 0.0 (forest10: 0.634 / 0.0) — Grok's 90.8% / 84.1% is on HIS simulated 1,000 virtual cows, a different population (see FIX_LOG audit #5(c)) |
| New fw-3 host tests | host/test_hal.c (P31 + UART park), test_flash_store.c (save_checked), test_guard.c (window), test_app_main.c (both variants) | all PASS (15 tests total in `make run`, exit 0, no warnings — the "14 tests" the old README row said was stale; the suite was already 15 in fw-3) |
| New fw-4 host tests (collar ID) | host/test_payload.c (21-byte advert), test_flash_store.c (v4 record + v3 migration), test_factory_cal.c (ID parse/range), test_app_main.c (ID end to end, both variants) | all PASS (15 tests total in `make run`, exit 0, no warnings) |
| Per-feature error vs sim (kept windows) | host/test_features.c | tilt 0.346° mean / 1.03° p95; gnorm 0.002–0.004; chew p95 6/min; mag_std 0.0001; vedba 0.0004 |
| De-rotation unit test | host/test_rotation.c | gnorm within 0.001 of canonical on two mounts; tilt 0.00° / 0.06° |
| Classifier end to end (host) | host/test_classifier.c | matches test_features (PASS) |
| DW12 driver + bit-bang I2C | host/test_dw12.c vs mock slave | PASS (init order, FIFO oldest-first, temp, NACK) |
| Fast GPIO path / LED / unused pins | host/test_hal.c | PASS (I2C release actually releases; LED active-low; pull-downs) |
| Guard state machine | host/test_guard.c (both variants) | PASS (2-sample DOWN, flash latch, cal-offset setter) |
| Flash record v4 + save triggers | host/test_flash_store.c | PASS (v4 44-byte record; v1+v2 rejected; v3 migrated with ID 0; collar_id change triggers a save; GC gate at free < 76; 300-min loop: nothing before minute 256) |
| B1 end to end | host/test_shift.c | PASS (cow2 w752: rumination WITH the shift, walking WITHOUT) |
| Start delay | host/test_start_delay.c | PASS (0–10 s, MAC- and boot-sensitive, all buckets filled) |
| Factory cal parser + offset + ID | host/test_factory_cal.c | PASS (±300 mV clamp, reject outside; `ID <n>` parses; 1..300 accepted, 0/301+/non-numbers rejected) |
| Payload encoding | host/test_payload.c | PASS (byte-exact; 21-byte advert, ID at adv[7..8], payload at adv[9..20]) |
| Target build | — | **NOT POSSIBLE on this VM** (no Keil, no ARM toolchain); host gcc `-fsyntax-only` against stub SDK headers passes — that is a parse check, not a build |
| I2C effective rate | — | **UNMEASURED** — target ≥ 400 kHz, must be scoped on the bench (T2) |
| Sleep / advert current, BLE range, brown-out | — | **UNMEASURED** — planning figures only (POWER_BUDGET.md); T2/T3/T8 are the evidence |
| Classifier accuracy on real collars | — | **UNMEASURED** — sim data only; field validation + per-herd re-fit still open |

**Review targets NOT met.** The review asked for ≥85% rumination
recall herd mean and ≥75% worst 5% on the rotated herd. Best
measured: 0.830 rumination recall / 0.642 worst 5% (sim eval,
orig+aug training); the C pipeline on the same herd is 0.796
(mounts 0–4, orig-only training — the training-set difference, not
a feature defect: on the identical protocol the C and sim numbers
agree to 0.009). Grok's 90.8% / 84.1% on his 1,000-virtual-cow set
is a different population (simulated cows); our replication of his
protocol on the 6 real cows gives 0.637 / 0.0 (see FIX_LOG audit
#5(c)). What would be needed is likely more real cows /
field labels for the eating class, and/or a chew-axis-aware
de-rotation (S2 was tried in fw-3: +0.007 rum R / +0.009 worst 5%
but −4.6 pts accuracy — not shipped).

**First-boot warm-up (field behaviour, measured in Python by exact
replication of the C update).** On a brand-new collar the median
estimate starts at the mean and converges at ~0.05 mg/window:
tilt error ~1.4° mean in hour 0, ~1–1.5° in hours 1–2, ~0.4° once
converged. A cow whose mean–median gap is ~100 mg (cow1) takes over
a day. Only the first day is affected: the median is saved to flash
as it converges, so reboots resume the progress. The de-rotation
anchor (running mean, tau ~22.7 h) has the same first-day caveat.
Measured day-1 classification (fw-3 cold-start eval: each test
mount tiled to 24 h, C EMA run from the shipped default): shipped
tree with the G24_C seed scores rumination 0.479 herd mean /
worst 5% 0.002 over day 1, vs 0.336 / 0.002 on the old (0,0,1000)
seed. After the 24 h wear-in the warm numbers apply. Do not score
the first day as if it were steady state.

## Build / test

```
cd host && make run LOCO_PY=~/workspace/.loco-venv/bin/python
```

`make run` = clean build of all 15 host tests + syntax-check +
unrotated LOCO check. It fails loudly if scikit-learn is missing —
the LOCO check needs it and system python3 does not have it. Point
it at a venv (one-time setup):

```
python3 -m venv ~/workspace/.loco-venv
~/workspace/.loco-venv/bin/pip install numpy pandas scikit-learn
make run LOCO_PY=~/workspace/.loco-venv/bin/python
```

Rotated evaluation (same mounts as the sim eval):

```
python3 prep_host_data_rotated.py 5   # data_rot0-4/ (mounts 0-4)
for m in 0 1 2 3 4; do ./test_features data_rot$m; done
# pool the five c_features.csv files, then:
python3 check_loco.py c_features_rotated.csv --ref 0.801,0.764,0.805
```

Target build: see `docs/BUILD.md`. Flashing: see `docs/FLASHING.md`.
First-board bench session: see `docs/BENCH_TEST_PLAN.md` (T1–T11, incl. T10b factory ID).

## What is untested on hardware

Everything that needs a board: the DW12 register writes against a real
LIS2DW12, the bit-bang rate, the ADC/VBAT path (the polling flow was
re-read from `adc.c` in fw-3 and a real bug fixed in code — the fw-2
code waited for a callback that POLLING_MODE never fires — but the
corrected read is still never run on hardware), the UART0 RX-event flow
for factory CAL (read from `uart.h`, never run), the factory `ID`
command and the advert ID bytes (host-tested end to end, never run
on hardware — bench T10), the GAP advert interval
(which TGAP pair the broadcaster path uses is unverified), the 45 ms
guard settle in real sleep, the LED polarity (netlist-verified,
not bench-verified), the 16 MHz clock assumption (timing uses the SDK
timer `WaitUs`, not cycle loops, so this should not matter — but it is
unverified), the P31 high-Z check after every VBAT reading (host test
proves the DDR state; the scope check that the pin really floats on
hardware is open), the flash/GC worst-case measurement (a save that
defers correctly on the host must be shown deferring on a nearly-full
SNV on hardware), and the whole T1–T11 bench list. Full list:
`docs/SDK_NOTES.md`. **Battery: ER14505 primary, non-rechargeable;
departs from the original MooSense C2 18650 spec; rationale documented
in `v4-analysis/new-model-design.md` §1.5; confirm at order time.**
SNV ID 0x80 is NOT in the untested list any more: it is verified safe
against the SDK source (`bcomdef.h:175-190` — 0x80 is above every
documented BLE NV range; see `docs/SDK_NOTES.md`).

## FIX_LOG — fix round v4.5-fw-2 (reviewer's round-4 list), 2026-12-04

Fix round `v4.5-fw-2`, 2026-12-04, for the reviewer's round-4
list (`../brief/ROUND4_FIX_LIST.md`: R1 BLOCKER, R2, R3, R4,
R5a/b/c — a full read of all 921 lines of `src/app_main.c`,
verified item by item against the v4.5 files before the list was
written). Raju said "Yes, fix the round-4 items". "Test" is the
host test that covers the change. All 15 host tests PASS in `make
run` from a clean build, exit 0, zero warnings (verified
2026-12-04). Every new/changed behaviour has a host test, and
every new test was shown to FAIL on the old code in a scratch
copy (`/tmp/fw2-old`, fw-1 sources + fw-2 tests — see the
fail-on-old-code paragraph at the end of each item), except R2,
which is a gateway-plan change and whose host test is a contract
test that passes on both (said plainly below). The firmware
version is `v4.5-fw-2` (`src/collar.h:16`,
`COLLAR_FW_VERSION`).

### R1 — Dead accelerometer reboots the collar forever — FIXED (BLOCKER)
The file promised "a beacon, not a brick" (`src/app_main.c:98-101`,
614-620) but `collar_start_complete()` started the 8 s watchdog
unconditionally, and the watchdog is fed only from
`collar_fifo_drain()`, which returns immediately while `s_dw12_ok`
is 0 — so with a dead accelerometer the collar reset at 8 s,
before the 10 s tick retry ever ran, and kept rebooting. Fix
(`src/app_main.c:428-445`, `666-676`): `collar_start_complete()`
starts the watchdog only `if (s_dw12_ok)`, and
`collar_tick_event()` starts it inside the successful DW12 retry.
With the accelerometer down the collar stays up as a beacon (tick
retries the init every 10 s); once the retry succeeds the
watchdog starts and the FIFO drains feed it, so the 8 s stall
backstop still works exactly when it is meaningful (DW12 up).
**Test:** `host/test_app_main.c` R1 section PASS (both variants) —
WHO_AM_I forced to 0x00 at boot (all 3 Init attempts fail), the
watchdog stays off through start-complete and three 10 s ticks
(30 s, still advertising), then WHO_AM_I restored and the next
tick's retry succeeds: watchdog starts, FIFO drains kick it.
**Fail-on-old-code:** the scratch copy (unconditional watchdog
start restored) FAILS 4 checks — the watchdog is already started
after start-complete with DW12 down.

### R2 — First adverts carry made-up data — FIXED (gateway-side; option (b) picked)
The first advert after every boot carries 3600 mV, 25 °C and zero
activity (`src/app_main.c:804-808`) for about a minute. **Choice:
option (b) — the gateway discards the first minute after a boot**
(`koratla-collar-gateway-plan/GATEWAY_PLAN.md` §4.2, new rule;
see below). Option (a) — hold the first advert until the first
real minute — was rejected for a reason the list did not state:
with a dead accelerometer no minute ever completes, so the
collar would never advertise at all, breaking the "beacon, not a
brick" promise this very round restores in R1. Option (b) keeps
the collar visible from boot (factory test, bench, gateway
liveness) and moves the discard to the Pi, which detects a boot
from the sequence jump. The rule: the ingester discards the
first record for a collar ID when (i) it is the first record ever
seen for that collar ID, or (ii) the sequence jumped by more than
60 since the last record for that collar (normal advance is
+1/minute; a boot jumps +10080, or +1 for a warm reset). Warm
resets (+1) are indistinguishable from a normal minute — one
placeholder minute per warm reboot is accepted and documented.
No firmware change for R2: the 12-byte payload has no flags
field and no free byte, so no boot marker can be added without
growing the advert.
**Test:** `host/test_app_main.c` R2 section PASS (both variants) —
a CONTRACT test, not a regression test: boot, the first advert is
the placeholder (temp byte 25, battery byte 110 = 3600 mV,
behaviour seconds all zero, boot sequence); one real minute
later the behaviour seconds sum to 60 and the sequence advanced
by 1. It passes on the old code too, by design — it pins the
contract the gateway rule relies on.

### R3 — Stale comment contradicts the A8 fix — FIXED (comment only)
`src/app_main.c:85-89` still said the SDK "does not expose" an
adv-end callback, while lines 33–39 in the same file said the
opposite. The parenthetical now says the callback exists at LL
level (`LL_EXT_AdvEventNotice`) and was wired up in v4.5-fw-1
(A8), with the median-of-3 window as the mitigation when the
notice is unavailable. Verified by reading the file after the
edit; no test (comment only).

### R4 — Guard window reset mid-collection — FIXED
`collar_guard_window_start()` (`src/app_main.c:383-393`) reset
the median collector on every call, and the tick calls it every
10 s — but a window with dropped samples runs up to 5 attempts
x 3 s (`GUARD_WINDOW_SPACING_MS` = 3000, `src/guard.h:119`) =
~12 s, longer than the tick, so a slow window was discarded
instead of judged. (The reviewer's "5 x ~3 s = 15 s" is confirmed
in substance: 5 attempts span ~12 s from first sample to fifth
finish.) Fix: if `s_guard_window_active` is already set, return
immediately — do not reset, do not start a second sample. The
only callers are the tick and the start event, and both are safe
under the early return (start event: window inactive at boot;
CAL path: sets active=0 when it abandons a window, so the next
tick restarts it). A lost GUARD_NEXT timer cannot stall the guard
here: the next event is armed by `hal_timer_start` in the finish
handler, and a dead task is caught by the watchdog (which runs
whenever the accelerometer is up, R1).
**Test:** `host/test_app_main.c` R4 section PASS (both variants) —
three tx_recent-dropped sub-samples (ADV_END just before each
settle), a tick in the middle, then two accepted sub-samples:
the window judges at attempt 5 (`guard_window_count()` 0,
`guard_last_sample_mv()` 3200 — the judged value, distinctive
against the 3600 mV start window).
**Fail-on-old-code:** the scratch copy (early return removed)
FAILS 2 checks — the window never judges (count 2, last sample
still 3600).

### R5a — New collar ID is not on air until the next minute — FIXED
The `ID <n>` success path replied `ID OK` but never rebuilt the
advert, so the old ID stayed on air until the next minute
boundary. Fix (`src/app_main.c:185-191`, `280-293`):
`collar_refresh_adv()` now remembers the last minute put on air
(`s_last_minute`, reset in `collar_Init`), and the ID handler
calls `collar_refresh_adv(&s_last_minute)` after the read-back
confirm. The sequence is unchanged (same minute), so the gateway
dedups it as the same record. In the normal factory flow the ID
is set before the first minute completes, so this re-advertises
the placeholder minute, which the gateway discards per the R2
rule.
**Test:** `host/test_app_main.c` R5a section PASS (both variants) —
`ID 77` → `ID OK 77`, advert bytes adv[7..8] read `4D 00`
immediately, sequence unchanged.
**Fail-on-old-code:** the scratch copy (refresh call removed)
FAILS 1 check — the advert still reads `00 00`.

### R5b — README misstates the rejected-ID reply — FIXED (doc only)
README said a rejected ID replies ``ID REJECT <n>``; the code
sends the fixed string `ID REJECT use ID 1..300`
(`src/app_main.c:249`). Corrected in README (this file) and in
`docs/BENCH_TEST_PLAN.md` T10b, which had the same wrong strings
(`ID REJECT 0` / `ID REJECT 301`). No test (doc only).

### R5c — Once-a-minute false 150 ms drop — DECISION: stamp KEPT, documented
`collar_refresh_adv()` stamps `s_last_radio_ms` at the minute
boundary when the payload is updated, even though no
transmission happens exactly then (the controller advertises
every 10 s on its own schedule), so one guard sub-sample per
minute can be falsely dropped as tx_recent. Moving the stamp to
the advert-end event alone was considered and REJECTED: the
ADV_END notice (A8) is the accurate stamp, but the refresh_adv
stamp is its fallback if the notice is ever disabled or does not
arrive, and losing tx_recency entirely is worse than an
occasional dropped sub-sample — the 5-attempt window absorbs it.
Recorded as a known harmless false drop in the comment at
`src/app_main.c:205-216` and here. No code change, no test.

### Mirror / scatter — CHECK ADDED (no code change)
The round-4 list asked for the scatter-file check (RETAIN_SEQ
must be marked UNINIT, or the mirror is always invalid) to be
added to `docs/BENCH_TEST_PLAN.md` and `docs/BUILD.md`. On
checking, it was ALREADY in both: `docs/BUILD.md` step 7
(scatter UNINIT + retained-SRAM-bank placement) and
`docs/BENCH_TEST_PLAN.md` T4 (mirror-survives-reset check +
scatter check). Nothing was duplicated; the check is recorded
here as verified-present. Bench T4 was extended with the R1
bench check instead (see below).

### Bench plan updates (this round)
- `docs/BENCH_TEST_PLAN.md` T10b: reject strings corrected to
  `ID REJECT use ID 1..300`, and the ID is now on air
  immediately after `ID OK` (R5a) — capture the advert at once,
  no need to wait a minute.
- `docs/BENCH_TEST_PLAN.md` T5b (new): dead-accelerometer boot
  (R1) — boot a collar with the accelerometer unresponsive (U2
  not fitted or faulty): the advert must stay present
  continuously for 60 s+ with no reset; the sequence must NOT
  jump +10080 repeatedly (repeated +10080 jumps = reboot loop,
  the old bug). Once the accelerometer answers, normal
  operation resumes (watchdog starts, windows classify).
- `koratla-collar-gateway-plan/GATEWAY_PLAN.md` §4.2: R2
  first-minute-after-boot discard rule (see R2 above).

### What is still NOT verified (honest list — unchanged from fw-1)
- Keil target build: impossible on this VM (no Keil, no ARM
  Compiler 5, no arm-none-eabi-gcc) — no `.hex` / `.bin` / map.
  The host `make syntax-check` (gcc `-fsyntax-only` against stub
  SDK headers) passes; that is a parse check, not a build.
- Bench: R1 dead-accel boot (T5b), R2 gateway discard rule (Pi
  ingester — no code exists yet), adv-end notice firing on
  hardware (T3), retention mirror surviving a reset (T4),
  P31 high-Z, flash/GC worst case — all procedures, no hardware.
- Company ID 0xFFFF is test-only (A7 — needs Raju's decision).
- Classifier targets NOT met on real cows (0.830 rum R / 0.642
  worst 5% vs 0.85 / 0.75); cold-start rerun blocked (A2 —
  numbers from the existing fw-3 JSON, 0.479 / 0.002).
- Do NOT order 200 units from this release.

## FIX_LOG — fix round v4.5-fw-1 (Grok round-3 list), 2026-12-03

Fix round `v4.5-fw-1`, 2026-12-03, for Grok's round-3 list
(assessed in `../brief/ROUND3_ASSESSMENT_by_MUSE.md`: 38 items —
12 DONE / 16 PARTIAL / 10 NOT DONE). Raju said "Yes, fix the
fixable items" and "Make new folder with v4.5". "Test" is the host
test that covers the change. All 15 host tests PASS in `make run`
from a clean build, exit 0, zero warnings (verified 2026-12-03;
the suite takes ~47 s, most of it the 48 h A4 loop in
`test_app_main` ×2 variants). Every new/changed behaviour has a
host test, and every new test was shown to FAIL on the old code in
a scratch copy (see the fail-on-old-code paragraph at the end of
each item). The firmware version is `v4.5-fw-1`
(`src/collar.h:32`, `COLLAR_FW_VERSION`).

### A8 — Guard B7: wire up the controller adv-end callback — FIXED (accuracy improvement; median window stays primary)
The fw-3 claim "no controller adv-end callback exists" was WRONG
and is corrected here, in `docs/SDK_NOTES.md`, and in
`src/guard.h`. Only the GAP-role callback table has none
(`gapRolesCBs_t`: `pfnStateChange`/`pfnRssiRead`); the LINK-LAYER
API has one: `LL_EXT_AdvEventNotice(uint8 taskID, uint16 taskEvent)`
(`~/workspace/collar-fw/sdk/components/ble/controller/ll.h:2160-2178`
— "enable or disable a notification to the specified task using
the specified task event whenever a Adv event ends. A non-zero
taskEvent value is taken to be 'enable', while a zero valued
taskEvent is taken to be 'disable."`; returns
`LL_STATUS_SUCCESS` / `LL_STATUS_ERROR_BAD_PARAMETER`; the HCI
wrapper `HCI_EXT_AdvEventNoticeCmd` is in the same file). New
`hal_adv_end_notice_enable(task_id, event)`
(`src/hal_phy6252.h:235`, `src/hal_phy6252.c:376`) calls
`LL_EXT_AdvEventNotice` (header `src/hal_phy6252.h` now includes
`ll.h`; host stub `host/stubs/sdk/ll.h` declares the SDK signature).
Free event bit `COLLAR_EVT_ADV_END` 0x0200
(`src/collar_events.h:30`; used bits were 0x0001–0x0100 and 0x8000
is `HAL_SYS_EVENT_MSG`). `collar_Init` enables the notice after
`hal_gap_start()` (`src/app_main.c:825`; return ignored on purpose
— the fallback is the app-side stamp, so a controller that never
notifies costs nothing) and `collar_ProcessEvent` handles it
(`src/app_main.c:889-901`): stamps `s_last_radio_ms` and sets
`s_radio_touched`, so a guard sub-sample within 150 ms of the REAL
advert end is dropped as `tx_recent` instead of using the app's
advert-setup time. **Caveat, stated honestly:** the header alone
does not prove the notification fires for LEGACY advertising —
bench T3 must confirm it fires once per advert (see
`docs/BENCH_TEST_PLAN.md` T3). The median guard window (audit #3)
remains the primary mechanism; this notice is an accuracy
improvement, not a dependency. The old "no callback exists" line
in the Audit #3 section below and in `src/guard.h` is corrected.
**Test:** `host/test_app_main.c` A8 section PASS — the stub's
`app_stub_adv_end_notice_called()` proves `collar_Init` enabled
the notice; firing `COLLAR_EVT_ADV_END` then a sub-sample 45 ms
later is dropped (window count 0), the next three sub-samples are
accepted and the window judges NORMAL with no minute completed.
**Fail-on-old-code:** a scratch copy with the `COLLAR_EVT_ADV_END`
handler deleted FAILS with 4 checks (the first sub-sample is
accepted instead of dropped, every count shifted by one).

### A6 / Grok N5 — Mid-burst I2C abort, window completes — FIXED (was "LEFT AS IS")
The gap was a missing host test, not missing code: `i2c_bb_read_multi`
(`src/i2c_bb.c:172`) does START, addr+W, reg, RESTART, addr+R, reads
len bytes, STOP, and on a NACK it STOPs and returns -2; the app
retries `dw12_read_fifo` once (`collar_fifo_drain`). New fault
injection in the mock DW12 slave (`host/stubs/hal_stub.c:106`,
`host/stubs/hal_stub.h`): `stub_dw12_fail_next_burst_read()` arms a
one-shot NACK of the read-address byte, firing ONLY when the burst
started at register 0x28 (the FIFO burst) — the earlier version
fired on the NEXT read address of ANY kind and was consumed by the
`dw12_fifo_samples` (reg 0x2F) read before the burst, so the test
passed only via carried-over partial windows, not via the burst
retry (that weakness is fixed by the `s_burst_base == 0x28` gate).
**Test:** `host/test_app_main.c` A6/N5 section PASS — the NACK fires
exactly once, the burst read retries and succeeds, and a minute
completes (sequence advances) after the aborted burst. **Fail-on-old-code:**
a scratch copy with the arming function made a no-op FAILS the
NACK-count check (got 0, want 1).

### A5 — UART pins parked after CAL, end to end — FIXED (was fw-3 test_hal only)
fw-3 proved the park in `test_hal.c` but never proved `CAL_END`
actually calls it. The target `hal_factory_uart_deinit()`
(`src/hal_phy6252.c:218-233`) already calls the real
`hal_uart_pins_park()` after `hal_uart_deinit(UART0)`; the gap was
the STUB: `hal_factory_uart_deinit()` in
`host/stubs/app_stub.c:272` now calls the REAL
`hal_uart_pins_park()` (`src/hal_gpio_fast.c:93`) instead of just
flipping the on-flag, and `hal_factory_uart_init()` in the same
file (`app_stub.c:256`) now models the UART mux taking the pins
(P9 output, P10 input) — without that, P9 was never an output in
the stub and the DDR check would have passed vacuously. The app's
`collar_Init` explicitly resets all task statics (see A3) so the
multi-boot host test is faithful. **Test:**
`host/test_app_main.c` A5 section PASS — P9 is an output while the
UART is up, then `CAL_END` de-initialises the UART and leaves
P9/P10 DDR 0 with pull-downs. **Fail-on-old-code:** a scratch copy
with the park call removed from the stub FAILS with 3 checks (P9
DDR, P9 pull-down, P10 pull-down).

### A3 — First guard sample on start delays 0/50/104/106 ms — FIXED
The N1 fix (fw-3) gated the radio stamp on `s_adv_enabled`, but the
sweep was never run: old code drops the first sample when
delay+45 ms < 150 ms (delays 0/50/104); 106 ms is just outside.
Required for the test to be faithful: `collar_Init` now explicitly
resets all task statics (`src/app_main.c` — `s_dw12_ok`,
`s_guard_sampling`, `s_last_radio_ms`, `s_radio_touched`,
`s_adv_enabled`, `s_last_tick_ms`, `s_last_fifo_ms`, `s_wdt_on`,
`s_start_pending`, `s_cal_uart_on`, `s_cal_pending`, `s_cal_len`,
`s_guard_window_active`, `s_win_attempts`, `s_flash_save_pending`,
`s_have_adv`, `s_tamper_open`; `s_store` is NOT reset — it is
loaded from flash), because host multi-boot tests otherwise carry
`s_adv_enabled=1` across boots and the Init refresh stamps the
radio. **Test:** `host/test_app_main.c` A3 section PASS —
`boot_with_delay_target()` searches (addr last byte 0..255,
boot_count 0..499) for an exact FNV start delay and the first start
sub-sample is ACCEPTED on all four delays (window count 1).
**Fail-on-old-code:** a scratch copy with the N1 stamp gate
reverted FAILS the N1 check and the 0/50/104 ms sweep checks (window
count 0 — dropped); the 106 ms check passes, as designed.

### A4 — Sequence rollback: retention-RAM mirror — FIXED
The +10080 jump alone (fw-3) cannot fix reset-after-run rollback:
rollback = runtime minutes regardless of jump size — a cell can
sit below 3.33 V unsaved for weeks (>7 days), and each unsaved boot
adds +10080 (the fw-3 "~7 unsaved boots wrap" residual). New
`src/retain_seq.h` + `src/retain_seq.c`: an 8-byte mirror (magic
`0x52455152` "RSEQ" + uint16 seq + CRC-16/CCITT-FALSE over the 2
seq bytes), updated every minute in `collar_minute_done()`
(`src/app_main.c:550`) and at boot (`app_main.c:769-770`);
`retain_seq_boot()` (`retain_seq.c:75`) returns the circular
maximum of saved+10080 (`RETAIN_SEQ_JUMP_MIN`, `retain_seq.h:55`)
and mirrored+1. Write order is seq→crc→magic (magic last = commit
flag). Consecutive resets with no runtime now advance by 1 instead
of +10080 each. **Keil/scatter requirement (not a host-test item):**
the mirror must sit in a SRAM bank retained in deep sleep (same
banks the OSAL task state uses) and the Keil scatter file must mark
the region UNINIT or the mirror is always invalid — graceful
degradation: it falls back to the +10080 jump, no worse than fw-4.
Placement is `__attribute__((section("RETAIN_SEQ"), zero_init))`
under `__ARMCC_VERSION` only (gcc does not know `zero_init` — it
would break the zero-warnings rule); the host build uses a plain
section attribute. The SDK sleep-retention API
(`hal_pwrmgr_RAM_retention()`,
`~/workspace/collar-fw/sdk/components/driver/pwrmgr/pwrmgr.c:390-430`)
is for sleep, not reset — verified by reading; no Keil project or
scatter file exists in this repo, so the scatter step is documented
in `docs/BUILD.md`, not done. **Test:**
`host/test_app_main.c` A4 section PASS — unit-level circular-max
(cold boot uses the jump; 100 min unsaved → jump wins; 10 days
unsaved → mirror wins 19401; wrap case → mirror wins circularly
8465) and app-level: 3 healthy minutes save a boot record (SNV seq
15083), 48 h low (2,880 iterations, 2,232,000 samples = 17,856
windows = 2,976 minutes — 25 drains of 31 samples is 6.2 windows
per iteration, so the sequence advances 2,976, not 2,880), NO flash
save during the 48 h low, mirror tracks the live sequence
throughout, and a warm reset after the 48 h low gives
saved+10080 = 25163 — no rollback. **Fail-on-old-code:** a scratch
copy with `retain_seq_boot()` returning the jump only and
`retain_seq_update()` a no-op FAILS with 6 checks (the two
mirror-wins unit cases and all four app-level mirror-tracking
checks; the 48 h warm-reset check still passes on the jump alone,
as designed — the jump covers 48 h, the mirror covers longer).

### A2 — First-boot gravity: cold-start rerun — NOT RERUN (blocked); persistence proven by test
The seeding (G24_C) was already done in fw-3; the assessment's
missing pieces were (a) persistence/flagging evidence and (b) a
cold-start rerun on the harness's actual cows. (a) is now proven:
the save-after-defer test in `host/test_app_main.c` shows a saved
record carries the G24_C-seeded gravity mean (checked in the A4
section). (b) **BLOCKED:** the eval rerun
(`eval_rotated.py --variant S --protocol loco --class-weight
balanced --cold-anchor g24c`) could not be run — `v4.5/sim/` has
`simulate_v44.py`, not the `simulate.py` the import expects
(`import simulate as s1` at `eval_rotated.py:49`; `simulate.py`
exists only in `v4.1-sim/`), and a system security notice then
prohibited running/loading/importing that content or pointing
environment variables at cross-version PYTHONPATH paths. The rerun
was NOT done and is NOT claimed. The numbers recorded here are the
existing fw-3 result file, read by plain reading (not a rerun):
`v4.5/firmware/host/eval_rotated_results_S_loco_balanced_cold-g24c.json`
— tree_rotated_loco rumination R **0.479**, worst5 **0.002**
(n=343760, acc 0.723; worst mounts cow3/cow4 at 0.0), on the 6 real
Zenodo cows (Japanese Black 5849025; ActBeCalf 13259482) — NOT
virtual cows; no 300-virtual-cow rerun exists. The day-1 payload
flag is NOT implementable without a format change (all 12 payload
bytes are assigned; a 13th byte = advert 22 bytes + a gateway
parser change — deferred; the Pi flags a collar's first 24 h from
first-seen time — recorded here, the gateway plan is NOT modified).

### A1, A7, C8 — NOT ATTEMPTED (recorded plainly)
- **A1 (Keil build / .hex / map):** impossible on this VM — no
  Keil MDK, no ARM Compiler 5, no arm-none-eabi-gcc. The host gcc
  `-fsyntax-only` parse check passes; that is a parse check, not a
  build. Recorded in `docs/BUILD.md`.
- **A7 (company ID):** still 0xFFFF (test-only) in `src/collar.h`.
  Registration is Raju's decision; no ID is invented, and the
  service-data UUID fallback is NOT used (the assessment showed it
  is not a valid substitute — different advert structure, and
  16-bit UUIDs are also SIG-assigned).
- **C8 (classifier targets ≥0.85 rum R / ≥0.75 worst 5%):** needs
  real-cow data / a per-herd re-fit, not a code fix. Current
  real-cow numbers, stated honestly: shipped tree unrotated LOCO
  0.817 / 0.776 / 0.851, rotated 0.808 / 0.764 / rum R 0.830, worst
  5% 0.642; Grok's protocol replicated on the 6 real cows → 0.637
  rum R, worst 5% 0.0; Grok's 90.8% / 84.1% is virtual-cow only.

### Part B — spec corrections (all eight amended; spec is now `../brief/MUSE_v4.5_change_list.md`, renamed from `MUSE_v4.4_change_list.md`)
- **B1 (SLEEP_ON):** the assessment's evidence supports option
  (b) — drop the sleep-duration claim and rewrite T5. SLEEP_DUR
  arithmetic verified against DS11811 Rev 8 Table 71: default
  0000 = 16/ODR, 1 LSB = 512/ODR, so SLEEP_DUR=n is
  (16+512n)/ODR; SLEEP_DUR=1 at 12.5 Hz = **42.24 s** (the old
  "40.96 s" omitted the 16/ODR base) — and with SLEEP_ON=0 the
  duration does nothing. Comment fixed in `src/dw12.h:59` and
  `host/test_dw12.c:50`; T5 rewritten in `docs/BENCH_TEST_PLAN.md`
  and in the spec §2.2; the stale "40.96 s" in
  `docs/BENCH_TEST_PLAN.md:89`, `docs/SDK_NOTES.md:230`, and
  `pcb/README.md:194,244,248,577` is corrected to 42.24 s.
- **B2 (left-justified §2.2):** the sentence is added to spec §2.2
  (raw 16-bit value must be arithmetic-shifted right by 4);
  `host/test_shift.c` is kept.
- **B3 (LED active-low):** spec §1 pin map and §2.4 now say
  "P18 (pin 11) LED (active-low: on = P18 LOW)"; firmware README
  fix #2 already said it. T11 stays a bench item.
- **B4 (C1525 stock):** re-checked live 2026-12-03 — the JLCPCB
  part page (crawled 2026-12-03 16:17 UTC) shows C1525 =
  CL05B104KO5NNNC, **Basic**, PCBA Type "Economic and Standard",
  **Availability: InStock**, from $0.0021; corroborated by
  third-party snapshots (tscircuit 2026-10-01: 21,746,445 in stock;
  2026-11-07 official JLC API: 26,574,876, can_purchase true,
  is_basic true; cartercole 2026-11-13: 31,892,084). The 28 Nov
  "out of stock" finding could NOT be found in the v4.5 files;
  `pcb/mfg/BOM_full.csv` says C1525 "VERIFIED Basic on JLCPCB
  30 Nov 2026". **C1525 stays the design part;** Yageo C60474
  stays documented as the drop-in fallback (Extended) if C1525
  ever goes out of stock; do NOT silently revert; re-check at
  order time (stock changes daily). The $0.0035 @100 tier in
  `pcb/scripts/bom_priced.py` stands (the $0.0021 is a higher
  tier).
- **B5 (forest vs tree):** spec §0 and §2.4 now say the single
  depth-6 tree ships, with the sim numbers as the reason: tree
  79.6% acc / 0.772 F1 / rumination R 0.810 vs forest10 80.9% /
  0.773 / rum R 0.706 — the tree wins on rumination recall and is
  simpler; shipped retrained tree LOCO 0.817/0.776/0.851
  unrotated, 0.808/0.764/0.830 rotated, worst 5% 0.642.
- **B6 (one lifetime assumption set):** `pcb/POWER_BUDGET.md` now
  has a "Canonical assumption set" section — 1,890 mAh usable;
  ≈30 µA default / 7.2 yr, ≈40.4 µA @25 Hz/10 s / 5.3 yr, ≈58 µA
  @25 Hz/2 s / 3.7 yr; every figure labelled [datasheet] /
  [estimate] / [brief]; T2 target ≤35 µA average @12.5 Hz/10 s.
  The brief §0 line "worst stack is 2.1 yr" and Grok's "17 µA
  (range 15–25 µA)" are NOT this budget's numbers (worst case is
  3.7 yr at 25 Hz/2 s) — the brief is amended accordingly.
- **B7 (one FX rate):** **₹93/$ dated 28 Nov 2026** (the dated
  one; v4.4 files used undated ₹92.3). `pcb/scripts/bom_priced.py`
  FX 92.3 → 93.0, `pcb/mfg/BOM_priced.csv` regenerated from the
  script; brief §4 header → ₹93 dated 28 Nov 2026; ENIG delta
  recomputed exactly ($20×1.4396×93/100 = ₹26.8; $30×1.4396×93/200
  = ₹20.1; delta totals ≈ ₹45/₹37); per-collar table gross totals
  recomputed by scaling the PCBA share ×93/92.3 (Cheapest @100
  ₹702→₹707, total ₹1,232; @200 ₹603→₹608, total ₹1,133; Safer
  @100 ₹795→₹801, total ₹1,431; @200 ₹693→₹698, total ₹1,328).
  **Net-of-GST columns are NOT recomputed** — the GST-credit split
  is not documented in recomputable form (the credit/PCBA-share
  ratio differs @100 vs @200, so it is not proportional) — the
  spec footnotes this and says re-derive at order time.
  `cost43_100.py` does not exist, so the §4 table cannot be
  regenerated from a script.
- **B8 (temperature register):** **the FIRMWARE's OUT_T 0x26
  (8-bit, 1 °C/LSB, 0 LSB = 25 °C).** Reasons: it is the
  implemented and host-tested behaviour (`host/test_dw12.c` temp
  test: 0x26 value 0x05 → 30 °C, 0xFF → 24 °C; `dw12_read_temp_c`
  = 25 + int8); datasheet §8.10 documents OUT_T as THE
  temperature output; the 12-bit 0Dh/0Eh pair is a different
  register pair (already noted in `docs/SDK_NOTES.md:234-237`);
  the payload byte is int8 °C trend-only (±15 °C offset), so
  1 °C/LSB is ample. Spec §2.3 now says 0x26; the decision is
  recorded in `docs/SDK_NOTES.md`.

### Part C gaps — N5 host test + stale "+1440" — FIXED
- N5: the missing host test is the A6 section above (burst-only
  fault injection + retry + minute completes).
- Stale "+1440": `src/flash_store.c:265` comment corrected to
  "+10080" (+ mirror note); `docs/BENCH_TEST_PLAN.md:74` (T4)
  corrected to "+10080 + mirror". `app_main.c:710` and the README
  FIX_LOG mentions of "+1440" are historical (the fw-3 round) and
  are left as written.

### Part E bench items — procedures only, updated where the fixes change them
T2/T4/T5/T11 stay open (no hardware exists — no bench result is
claimed). `docs/BENCH_TEST_PLAN.md` is updated: T4 (+10080 +
mirror), T5 (42.24 s + the SLEEP_DUR readback claim dropped),
T3 (adv-end notice — confirm it fires once per advert for legacy
advertising), T9 (temperature 0x26). Header updated to v4.5.

### What is NOT fixed / NOT verified (v4.5-fw-1)
- Keil build / .hex / map file: impossible on this VM (A1).
  No binary delivered.
- Company ID 0xFFFF (test-only): Raju's decision (A7).
- Classifier review targets (≥0.85 rum R, ≥0.75 worst 5%) on the
  LOCO protocol: NOT met (0.830 / 0.642) — see C8 above.
- Cold-start day-1 worst 5% ≈ 0 even with the G24_C seed (see A2
  above) — the rerun was blocked, not run.
- Bench items T2/T4/T5/T11: procedures only, no hardware.
- The retention-RAM mirror needs the Keil scatter UNINIT step and
  bench confirmation that the mirror survives a reset (A4).
- The adv-end notice needs bench confirmation that it fires for
  legacy advertising (A8 / T3).

## FIX_LOG — fix round v4.4-fw-4 (collar ID), 2026-12-03

Fix round `v4.4-fw-4`, 2026-12-03, for Raju's decision of the same
day (gateway plan §2.3): every collar gets a fixed per-device ID —
2 bytes, 0–65,535, in practice 1–300, one per device — set at the
factory through the collar's existing UART calibration interface,
stored in flash, and broadcast in every advert. Raju said "Yes, add
the collar ID to the firmware." "Test" is the host test that covers
the change (all 15 PASS in `make run`, exit 0, no warnings).
Fail-on-old-code: the new tests reference new APIs
(`factory_cal_id_arg`, `FACTORY_CAL_SET_ID`, `collar_id`, the
3-argument `payload_build_adv`) that do not exist in fw-3 code, so
none of the four updated tests even compiles against fw-3 sources
(demonstrated in a scratch copy with the fw-3 sources restored:
`test_payload` fails with "too many arguments to function
'payload_build_adv'", `test_factory_cal` with
"'FACTORY_CAL_SET_ID' undeclared", `test_flash_store` /
`test_app_main` with "'collar_store_t' has no member named
'collar_id'"); the advert-layout change is additionally proven at
runtime by a throwaway driver on the old payload code — the old
advert is 19 bytes, byte 7 is the first payload byte (eat seconds),
and bytes 19–20 stay at the 0xAA sentinel, so the new 21-byte
checks fail exactly as designed. The 12-byte payload layout, the
classifier, and every bench item are untouched.

### Storage — flash record v4 (44 bytes, v3 migrated) — IMPLEMENTED

`src/flash_store.h:92-103` (`FLASH_STORE_RECORD_LEN` 42 → 44,
`FLASH_STORE_VERSION` 3 → 4, `FLASH_STORE_RECORD_LEN_V3` 40);
`src/flash_store.c:23-48` (`store_record_t`: `collar_id` at 38–39,
`reserved2` at 40–41, CRC at 42). **Route chosen: extend the record
to v4, NOT a separate SNV item.** Reasons: (1) the ID is part of the
device's identity and must be saved atomically with the rest of the
record — a second SNV item would double the write/GC exposure on
every factory set and could leave the ID and the calibration out of
sync after a brown-out mid-write; (2) SNV ID 0x80 is the only ID
verified safe against the SDK's documented BLE ranges (audit #6) —
a second item would need a fresh safety check against the SDK
source; (3) the v3 prefix (first 38 bytes) is byte-identical, so
migration is a plain field copy. **Record size is 44, not 42:**
adding 2 bytes to the 40-byte v3 record gives 42, but the struct
holds int32 members so its alignment is 4 and `sizeof` rounds 42 up
to 44 — 2 indeterminate tail-pad bytes would have gone to flash and
the GC gate (`RECORD_LEN + 32`) would have been 2 bytes short of
the real write. The v4 record is therefore 44 bytes with an explicit
`reserved2` uint16 and the CRC over bytes 0..41 (`offsetof`, so the
CRC follows the layout automatically). The GC gate is now free < 76.
**Migration:** `flash_store_load()` reads a 40-byte v3 record, checks
its CRC, copies every field, sets `collar_id = 0` ("unset" — a v3
collar never had an ID), and explicitly clears the "last saved"
snapshot, so `flash_store_should_save()` returns true and the normal
save discipline re-saves the record as v4 at the next opportunity
(under the guard gate, like any other save). v1/v2 records are still
REJECTED (rc -2, defaults used). `flash_store_should_save()` also
triggers on a `collar_id` change (belt-and-braces: the factory set
saves directly).
**Test:** `host/test_flash_store.c` — v4 round-trip (all fields incl.
ID 42), ID survives a simulated reboot (fresh in-RAM store loads the
same SNV record), v3 migration (fields copied, ID 0, re-save as v4
proven — the test first snapshots a v4 record with exactly the
migrated values, so `should_save()` after the migration can only be
true because the snapshot was cleared), v1/v2 rejection, CRC
corruption → defaults, ID-change triggers, GC gate boundaries
free=75 defers / free=76 saves. All PASS.

### Factory setting — `ID <n>` on the existing UART CAL interface — IMPLEMENTED

`src/factory_cal.h:59-79` (new `FACTORY_CAL_SET_ID` command kind,
`factory_cal_id_arg()`); `src/factory_cal.c:41,68-95` (parser accepts
`ID <n>` — case-insensitive, whitespace-tolerant, exactly one
numeric token; `factory_cal_id_arg()` accepts 1–300, rejects 0
("unset"), 301+, non-numbers, missing/extra tokens, NULL);
`src/app_main.c:226-262` (new `ID <n>` handler in the factory
CAL_RX path). **Exact command (same UART0 P9/P10 115200 path as
`CAL`, same 60 s window after boot):**

```
ID 42
```

The handler validates the range, then saves `s_store` **bypassing
the guard gate — exactly like `CAL`**: the bench supply holds the
rail at 3.30 V, so the flash latch may be clear (the latch only sets
on a battery that has been seen above 3.33 V) and the save must not
be blocked by it. It then reads the record back with
`flash_store_load()` and replies `ID OK 42` only if the read-back
value matches, else `ID FAIL ...`. A rejected ID replies
`ID REJECT use ID 1..300` and leaves the stored ID untouched. `VER` / `?`
now report `id=<n>` alongside the version and offset, and the
factory command list reads `CAL VER ID <1..300> ?`.
**Test:** `host/test_factory_cal.c` (parse + range edges incl. 1/300
accepted, 0/301/99999/non-number rejected, out-pointer untouched on
reject) and `host/test_app_main.c` end to end (feed `ID 42` on the
stub UART → `ID OK 42` reply + SNV record holds 42; `ID 0` →
`ID REJECT` + stored ID stays 42; `VER` reports `id=42`). All PASS.
**Bench still open:** the UART0 RX-event flow was read from
`uart.h`, never run on hardware — the `ID` command needs the same
bench check as `CAL` (T10).

### Broadcast — 21-byte advert, ID after the company ID — IMPLEMENTED

`src/payload.h:48-73` (LAYOUT NOTE rewritten: Flags 3 B + MSD 18 B;
MSD length byte 0x0F → 0x11; `PAYLOAD_ADV_DATA_LEN` 19 → 21,
changed explicitly as the note demands); `src/payload.c:44-59`
(`payload_build_adv(&m, collar_id, adv)` — new 3rd argument; ID
little-endian at adv[7..8], payload at adv[9..20]); `src/collar.h:88-94`
(the stale `PAYLOAD_ADV_DATA_LEN 19` definition REMOVED — payload.h
is the single owner now, so the two files cannot drift apart again;
`host/stubs/app_stub.c` now includes `payload.h` for the macro);
`src/app_main.c:176-182` (`collar_refresh_adv()` passes
`s_store.collar_id`; `s_adv` is now 21 bytes). The 12-byte payload
is byte-identical and at its existing offsets *within the payload* —
only the advert grew. **Unset ID (0):** the collar still advertises
(bench testing needs this), the ID field reads 0x00 0x00, and the
gateway/Pi treat 0 as "unassigned" (gateway plan §2.3). **Case
label:** the ID is printed on the collar's case as a per-device
label at assembly — the shared case design (v4.4-pcb) cannot carry
a per-collar number, so the number goes on a label, not in the CAD.
**Test:** `host/test_payload.c` (byte-exact 21-byte advert for ID
0x0123; ID edges 0/300/0xFFFF little-endian; payload bytes identical
for different IDs; 0xAA sentinel proves no write past 21 bytes) and
`host/test_app_main.c` (after one minute the advert is rebuilt
carrying ID 42 at adv[7..8] = 0x2A 0x00, MSD length 0x11, payload
sequence still readable at adv[9..20]). All PASS. **Bench still
open:** advert ID bytes on air (BLE scanner, T9) and the 21-byte
advert at range (T8).

### Gateway plan — §2.3 now implemented

The gateway plan (`../koratla-collar-gateway-plan/GATEWAY_PLAN.md`
§2.3, dedup key `(collar ID, sequence)`) was written for this design
on 2026-12-03; this round implements the collar side of it. The
collar-ID → cow mapping lives on the Pi / in the dairy app and is
changed there when a collar moves; the collar is never re-flashed
for a reassignment. No gateway-plan file was modified in this round.

### What is NOT fixed / NOT verified (fw-4)

- Keil build / .hex / map file: impossible on this VM (round-2
  item 1). No binary delivered.
- Chunked flash writes: impossible through this SDK (audit #2).
  The mitigation is rare writes + pre-write gates + deferral.
- Classifier review targets (≥0.85 rum R, ≥0.75 worst 5%) on the
  LOCO protocol: NOT met (0.830 / 0.642). Met only on Grok's
  1,000-virtual-cow protocol (90.8% / 84.1% per Grok's re-review).
- Cold-start day-1 worst 5% ≈ 0 even with the G24_C seed (see
  audit #5(a)) — the first day is degraded; the 24 h wear-in
  stands.
- Bench items (all open): T2 I2C rate, T3 cold-cell, T4 magnet,
  T5 stall drain, T8/T9 range + 21-byte advert decode, T10 factory
  CAL **and the new factory `ID` command**, T11 LED current, plus
  the P31 high-Z hardware check, the flash/GC worst-case
  measurement (audit #2's required measurement), and the new
  advert-ID-bytes-on-air check (T9).
- Battery spec (ER14505 vs 18650): Raju's decision awaited
  (audit #4). Do NOT order 200 units from this release.

## FIX_LOG — fix round v4.4-fw-3 (audit + Grok re-review), 2026-12-02

Fix round `v4.4-fw-3`, 2026-12-02, for the Dec 2 audit
(`../v4.4-brief/AUDIT_VERIFICATION_by_MUSE.md`, 7 findings, all
verified real by the parent) and Grok's re-review of fw-2
(`../v4.4-brief/REVIEW_v4.4_fixed_by_Grok.md`,
`../v4.4-brief/MUSE_v4.4_firmware_fixes_round2_by_Grok.md`, findings
N1–N5 + round-2 items 1–6). Raju said "Yes, fix the findings."
"Test" is the host test that covers the fix (all 14 PASS in
`make run`, exit 0, no warnings). Bench items stay open — nothing
here claims a bench result. Fail-on-old-code: tests that reference
new APIs (`guard_window_*`, `save_checked`, `hal_vbat_en_*`,
`COLLAR_EVT_SUP_OUT`) cannot even link against fw-2 code; the P31
fail-on-old-code is demonstrated inside `test_hal.c` itself (the
stub models the `gpio.c:238` refusal); N1/N2 are demonstrated by a
scratch copy with only those two fixes reverted, which fails
`test_app_main` with 7 checks (see N1/N2 below). Supersessions are
stated where fw-3 replaces a fw-2 mechanism (guard 150 ms drop →
guard window; +1440 boot jump → +10080; (0,0,1000) defaults →
G24_C).

### Audit #1 — P31 battery divider never returns to high-Z — FIXED
`src/hal_gpio_fast.c:66-80` new `hal_vbat_en_init/low/idle()`:
direction set ONCE by SDK pin_init at init, then driven/idled with
direct DDR writes only (DR kept 0); the old `hal_vbat_en_low/idle()`
in `src/hal_phy6252.c` are deleted (declarations stay in
`hal_phy6252.h`, noting the implementations moved). The old path
called `hal_gpio_pin_init(P31, GPIO_INPUT)` after OUTPUT, which the
SDK refuses (`gpio.c:238` — returns `PPlus_ERR_INVALID_STATE`, DDR
unchanged), so P31 stayed OUTPUT LOW and drew 1.8 µA continuous
(3.6 V / 2 MΩ divider) — ~6% of the ~30 µA budget. Re-verified by
grep: P31 was the only OUTPUT→INPUT switch in the firmware (IRQ
registration is first-time INPUT; P34/tamper are INPUT-only).
`src/app_main.c:644` `collar_Init` now calls `hal_vbat_en_init()`.
Test: `host/test_hal.c` P31 section PASS — it runs the OLD pin_init
sequence against the stub (which models the `gpio.c:238` refusal)
and asserts DDR stays 1 (the fail-on-old-code demonstration), then
the new path: exactly 1 pin_init, low/idle cycles, DDR 0 after
every reading. Bench: the scope check that P31 really floats on
hardware is still open (new bench item).

### Audit #2 — Flash-write protection not as documented — FIXED as far as the SDK allows
New `hal_fs_free_size()` wrapper (`src/hal_phy6252.c:432`, calls
`hal_fs_get_free_size()`, `fs.h:214`; stub `host/stubs/sdk/fs.h`
created, stub model in `host/stubs/hal_stub.c`, scriptable via
`stub_fs_set_free_size()`, default 4096). New
`flash_store_save_checked()` (`src/flash_store.c:169`,
`FLASH_STORE_RECORD_LEN` 40 in `src/flash_store.h:82`): returns 0
saved; -4 defer when free < 40 + 32 = 72 (the write would trigger
inline GC, `osal_snv.c:108-118`); -5 defer when the fresh VBAT
sample is < 3330 mV; -6 defer when the flash latch is clear; -1
NULL. Deferral policy: the caller must NOT call `note_saved()` on
defer, so `should_save()` stays true and the app retries on a
later tick — a deferred record is never lost. `src/app_main.c`:
`collar_minute_done()` no longer saves directly; it sets
`s_flash_save_pending` when a save is due, and the save attempt
runs in the next guard-window judge (`collar_flash_save_attempt()`,
`app_main.c:310-321`) using that window's last sub-sample as the
fresh VBAT sample, plus `hal_fs_free_size()`. The CAL save path is
unchanged (bypasses the guard gate, documented bench-supply
justification). Chunking is NOT implemented and is impossible
through this SDK: `osal_snv_write()` is one atomic call and the GC
inside it cannot be split (`fs.c:618` fails outright if
len > free_size) — stated plainly here and in `docs/SDK_NOTES.md`,
not claimed. Test: `host/test_flash_store.c` `save_checked`
section PASS — happy path, GC gate boundary (free 71 → -4, no
write, seq stays; free 72 → saves), fresh-sample gate (3329 → -5;
3330 → saves), latch gate (-6), deferral-not-loss (should_save
stays true, retry saves). Bench: worst-case SNV+GC duration/current
on hardware still open (the audit's required measurement).

### Audit #3 — Battery protection does not track actual BLE TX — FIXED (redesign; adv-end notice added in v4.5-fw-1)
**Correction (v4.5-fw-1):** the fw-3 line "No controller adv-end
callback exists" was WRONG. Only the GAP-role callback table has
none (`gapRolesCBs_t` in `broadcaster.h` has only `pfnStateChange`
+ `pfnRssiRead`); the LINK-LAYER API has
`LL_EXT_AdvEventNotice(taskID, taskEvent)`
(`~/workspace/collar-fw/sdk/components/ble/controller/ll.h:2160-2178`).
v4.5-fw-1 wires it up (A8 above): `hal_adv_end_notice_enable()`
(`src/hal_phy6252.c:376`) posts `COLLAR_EVT_ADV_END` 0x0200 and the
app stamps `s_last_radio_ms` on the real advert end. Bench T3 must
confirm it fires for legacy advertising. The median guard window
below remains the primary mechanism; the notice is an accuracy
improvement, not a dependency. New guard
window (`src/guard.c:26-45`, `src/guard.h:101-116`,
`GUARD_WINDOW_SAMPLES` 3, `GUARD_WINDOW_SPACING_MS` 3000):
the app takes three VBAT sub-samples 3 s apart inside the 10 s
window and judges their MEDIAN (2 samples → the lower,
conservative; 1 → that value; tx_recent sub-samples are dropped
and not counted). The median + 3 s spacing breaks the 10 s advert
phase lock; the TPS3839 supervisor (Safer) is the primary
brown-out detector with the ADC median as slow confirmation.
Residual risk, stated honestly: a window with 2-of-3 post-TX dips
still judges low; Cheapest has no supervisor, so T3 bench is the
evidence. The fw-2 150 ms drop is DELETED (superseded). App wiring
(`src/app_main.c`): tick/start begin a guard window
(`collar_guard_window_start()`), sub-samples via new event
`COLLAR_EVT_GUARD_NEXT` 0x0080 (`src/collar_events.h:23`), judge
after 3 sub-samples or 5 attempts; radio enable + start completion
only after the judge. P34: the 10 s poll is DELETED; a falling-edge
interrupt registers in `collar_Init` when `COLLAR_VARIANT_SAFER`
(`app_main.c:654-661`, `hal_gpio_irq_register(PIN_SUP_OUT, 0, ...,
COLLAR_EVT_SUP_OUT)` 0x0100, `collar_sup_out_event()` at
`app_main.c:606`) and latches via `guard_sup_out_low()`
(`src/guard.c:191`): near-TX it sets a sticky flag only,
away-from-TX it forces RADIO_OFF + advert off. A guard fix found
while testing: `guard_sup_out_low()` used to reset the re-check
clock on a trip, costing an extra 60 s of recovery; it now takes
`(bool, now_ms)` and the re-check clock starts at trip time.
Tests: `host/test_guard.c` window section PASS (median 3600/2900/
3600 → NORMAL; two low-median windows → LOW; tx_recent drops not
counted; 2-sample judges lower; empty window no-op);
`host/test_app_main.c` (both variants) PASS — guard-window median
via the tick, P34 latch (Safer: near-TX flag only; away-from-TX →
RADIO_OFF + advert off; Cheapest: no-op).

### Audit #4 — Battery: ER14505 vs 18650 — RECORDED (docs only, no code change)
This is a documented design decision, not a hidden defect (audit
verification §4): the protected Samsung INR18650-30Q was explicitly
rejected in v2 (needs charging for 200 collars, DW01/BQ24074, heat
ageing at 45 °C, protected cells ₹558–705 and out of stock;
`v4-analysis/new-model-design.md` §1.5), and an 18650 cannot simply
be substituted (different size, voltage, needs charging circuitry +
a redesign). Recorded in this README ("What is untested on
hardware") and in `STATUS`: "Battery: ER14505 primary,
non-rechargeable; departs from the original MooSense C2 18650 spec;
rationale documented in v4-analysis/new-model-design.md §1.5;
confirm at order time." Raju's decision is still awaited — do NOT
order 200 units from this release on the audit's word.

### Audit #5 — Classifier misses targets — TARGETS STILL NOT MET (measured honestly)
(a) Seeding (Grok N3 / round-2 item 2): defaults are now G24_C
(-68, 709, 449) mg instead of (0,0,1000) — `src/flash_store.c:63-76`
(`flash_store_defaults()`, mean AND median) and
`src/features.c:174-177` (static `g_mean_q8`/`g_median_q8` inits,
`* 256` multiplication — NOT `<< 8` on the negative constant,
which drew a `-Wshift-negative-value` warning). Measured cold-start
improvement (new `host/eval_rotated.py --cold-anchor`, which tiles
each test mount to 24 h and runs the C EMA from the shipped default
— a FIXED cold anchor would be the wrong model, since it can never
de-rotate an unknown mount; `cold_start_expand()`,
`eval_rotated.py:177`): shipped tree, LOCO rotated, day-1 average:
G24_C seed rumination 0.479 / worst 5% 0.002 (eligible 60, cow1
excluded by the scaled threshold) vs old (0,0,1000) seed 0.336 /
0.002 — +0.143 rumination, +0.076 accuracy (0.723 vs 0.647). The
seed helps the mean but day-1 worst-case is still ~0; the median
slew in the simulation is modelled at its maximum rate (optimistic).
(b) Improvement attempts on the warm target metric (LOCO rotated,
variant S, balanced — all measured with `eval_rotated.py`, none
shipped because none beats the shipped tree overall): depth 7 /
leaf 10: 0.764 / 0.715 / 0.807, worst 5% 0.532; depth 8 / leaf 10:
0.766 / 0.712 / 0.819, worst 5% 0.597; depth 7 / leaf 20: 0.780 /
0.740 / 0.797, worst 5% 0.516 (deeper trees overfit the 6 training
cows); S2 chew-de-rotated: 0.762 / 0.730 / 0.837, worst 5% 0.651
(+0.007 rum R / +0.009 worst 5% but −4.6 pts accuracy — NOT
shipped, per the rule not to chase one metric with a worse model);
no class weights: 0.790 / 0.753 / 0.698, worst 5% 0.349 (much
worse); forest10 depth 7: 0.819 / 0.783 / 0.814, worst 5% 0.586
(mixed vs forest10 depth 6: 0.831 / 0.803 / 0.822, worst 5%
0.535); wider augmentation (roll/pitch/yaw/gain/bias spreads ×1.5,
16 aug mounts/cow, `--tag aug15`): tree 0.751 / 0.703 / 0.762,
worst 5% 0.407 — clearly worse; forest10 0.816 / 0.781 / 0.838,
worst 5% 0.548 — mixed, not better overall. The shipped tree stays
variant S, depth 6, leaf 20, balanced: rotated LOCO 0.808 / 0.764 /
0.830, worst 5% 0.642.
(c) Protocols, not conflated — and a correction to the fw-2 record:
Grok's re-review reports rumination 90.8% mean / 84.1% p5 on HIS
1,000-virtual-cow set (simulated virtual cows, after 24 h, mean
seeded) — targets met on THAT population. We re-ran Grok's
protocol ourselves (`--protocol grok`: Dirichlet time budget,
300 windows/mount) with the shipped tree on the 6 REAL cows:
rumination 0.637 / worst 5% 0.0 (forest10: 0.634 / 0.0). The gap
is the population, not the protocol: the resampling gives cow1
(~7 real rumination windows, undetectable by every model) a 32%
rumination share, so it drags the pooled mean and owns the worst
5%. Grok's simulated population has no cow1 equivalent. The fw-2
record's "targets met on the 1,000-cow set" stands only for
Grok's simulated population; on real cows the targets are NOT met
under either protocol. What would be needed: more real cows /
field labels (eating is still the weak class; CowBhave transfer
is poor — see round-2 item 6). `host/gen_tree_s.py` was NOT re-run
to ship a new tree: no candidate beat the shipped tree on the
target metrics without losing elsewhere.

### Audit #6 — Target build not completed — PARTLY CLOSED (no Keil on this VM)
(a) SNV ID 0x80: CLOSED as verified-safe. `bcomdef.h:175-190`
(BLE_NV_IDS): IRK 0x02, CSRK 0x03, SIGNCOUNTER 0x04, GAP Bond
0x20–0x5f, GATT config 0x70–0x79 — 0x80 is above every documented
BLE stack NV range; no customer range is documented in this SDK;
`osal_snv.c` has no ID range checks; the only other SNV users
found (`gapbondmgr.c`, `central.c` — central.c's calls are
commented out) use those same ranges. Evidence recorded in
`docs/SDK_NOTES.md` and `docs/BUILD.md` §7; re-verify only if the
SDK version changes. (b) P16/P17 crystal: new
`hal_clock_init_32k()` (`src/hal_phy6252.c:52`,
`hal_rtc_clock_config(CLK_32K_RCOSC)`, signature verified from
`clock.h:113`; `CLK_32K_XTAL=0` on P16/P17, `CLK_32K_RCOSC=1`,
`clock.h:45-48`; the RCOSC branch in `clock.c:134` does not touch
P16/P17), called first in `collar_Init()` (`src/app_main.c:636`).
SYS_CLK_XTAL_16M is the main 16 MHz crystal, different pins — not
confused with the 32 kHz RTC crystal. Keil bring-up check recorded
in `docs/BUILD.md` §7 (confirm the example's startup does not
override the selection). (c) ADC callback: re-verified from the
SDK source — and a REAL BUG found that was in no review (see
"Corrections found while fixing" below): the fw-2 code started the
ADC in POLLING_MODE and waited for a callback that can never fire;
`hal_vbat_adc_read_mv()` (`src/hal_phy6252.c:117`) now calls
`hal_adc_value_read(ADC_CH1)` after the start (the SDK demo
sequence, `adc_poilling_demo.c:258-261`). Still bench-unverified.
The Keil build itself remains impossible on this VM — stated
plainly, not faked. Company ID 0xFFFF stays test-only.

### Audit #7 — PCB and assembly — Q3 FIXED + build docs verified
Q3 moved +0.3 mm east, (28.7, 5.5) → (29.0, 5.5), in
`v4.4-pcb/kicad/cow_collar_v4.kicad_pcb` (footprint + 6 trace
endpoints: the /Q2_G stub, via stub and diagonal to Q2, and the
/VDD_BLEED pair to R15) and in `v4.4-pcb/scripts/design.py` (source
of truth) + `gen_pcb.py` (ref text, offset (2.8, 0) unchanged).
Measured from the board file: tightest Q3↔U1 pad clearance
0.152 → **0.358 mm** (2.4× the 0.15 mm DRC rule); H2 courtyard
margin 0.619 → 0.394 mm (true polygon — the earlier 0.05 mm was a
bounding-box-corner estimate); U1 courtyard gap 0.52 → 0.82 mm;
Q2 courtyard 1.34 → 1.15 mm. A north move was tried first on a
scratch copy and FAILED DRC with 4 violations (the 1.9 mm SOT-23
pad pitch vs U1's 2.0 mm pitch caps any y-shift at ~0.20 mm, and
pad 3 lands on the /Q2_G diagonal to Q2). Re-verified everything
after the move with KiCad 9.0.9 (installed from
`~/workspace/kicad-9.0.9-debs/`; the 7.0.11 CLI cannot run DRC on
a v9 file): ERC 0/0, DRC 0 violations / 0 unconnected, fit report
updated (rim 5.55 → 5.25 mm, screw 19.0 → 18.7 mm, cavity wall
6.87 → 6.57 mm — all still ≥0.5 mm by ≥10×, case unchanged),
Gerbers + drill + pos + BOM + schematic + STEP/GLB + JLC files +
zip re-exported (`scripts/export.sh`, exit 0; Q3 at 129.000000 mm
in the CPL; costs unchanged: Cheapest ₹909 @200, Safer ₹1102
@200). Build docs verified: `docs/BUILD.md` makes the Safer build
explicit (`COLLAR_VARIANT_SAFER=1`, with the hardware pairing:
Safer = Q1+R1+U6 fitted, LINK1 DNP; Cheapest = LINK1 0R hand-fit,
Q1/R1/U6 DNP — never both) and LINK1 hand-fit is documented there,
in the PCB README, and in `BOM_full.csv` (it is NOT in the JLC
BOM — Cheapest requires hand-fitting LINK1).

### Grok N1 — First guard sample dropped — FIXED
`collar_refresh_adv()` stamps `s_last_radio_ms` only when
`s_adv_enabled` (`src/app_main.c:187`); new `s_radio_touched` flag
(`app_main.c:136`, initial 0 stamp would otherwise look "recent"
for the first 150 ms after boot); `collar_start_complete()` no
longer stamps; Init no longer stamps after `hal_gap_start()`.
Test: `host/test_app_main.c` N1 section PASS — BD addr
{47,2,3,4,5,6} gives FNV start delay 4 ms at boot_count 6, and the
first guard sub-sample is accepted (window count 1, not 0).
Fail-on-old-code: a scratch copy with ONLY the N1 stamp gating
and the N2 jump reverted FAILS `test_app_main` with 7 checks
(first sub-sample dropped, window never completes, flash latch
never sets, advertising/watchdog/tick never start).

### Grok N2 — Sequence rollback after >24 h below 3.33 V — FIXED
Boot jump +1440 → **+10080** (7 days of minutes, uint16
arithmetic; `src/app_main.c:667-675`). Residual, documented:
frequent unsaved resets can still wrap uint16; the server must
compare with unsigned-difference arithmetic, as the payload spec
already states. Test: `host/test_app_main.c` N2 section PASS
(+10080 from a saved sequence; wrap 60000+10080=5544). The
fail-on-old-code scratch copy (see N1) also fails both N2 checks
(adv seq 2440 want 11080; wrap seq 61440 want 4544).

### Grok N3 — First-boot gravity — FIXED (seeded; see audit #5)
Defaults seeded with G24_C; cold-start day-1 rumination 0.479
vs 0.336 on the old seed. See audit #5(a) for the numbers and
the measurement method.

### Grok N4 — P9/P10 float after the CAL window — FIXED
New `hal_uart_pins_park()` (`src/hal_gpio_fast.c`, direct DDR
clear + pull-downs on P9/P10 — the direct-DDR method, since
`pin_init(INPUT)` on the UART TX output would hit the same
`gpio.c:238` refusal as P31), called from
`hal_factory_uart_deinit()` (`src/hal_phy6252.c:218`). Test:
`host/test_hal.c` UART park section PASS — the old path's refusal
is demonstrated, then the park gives DDR 0 + pull-downs on P9/P10.

### Grok N5 — Mid-burst I2C abort duplicating/dropping samples — FIXED in v4.5-fw-1 (A6 above)
Per the task: acceptable if T5 shows windows still complete. No
change; the caveat stays in fix #4. **v4.5-fw-1 update:** the
missing host test is now written — burst-only fault injection
(`host/stubs/hal_stub.c:106`) proves the burst read retries and
the minute completes after an aborted burst. See the v4.5-fw-1
FIX_LOG, A6.

### Round-2 item 1 — Keil build log / .hex / map file — NOT POSSIBLE on this VM
Stated plainly in `docs/BUILD.md` and here, not faked. The host
gcc `-fsyntax-only` parse check (now covering the `fs.h`/`clock.h`
additions) passes; that is a parse check, not a build.

### Round-2 items 2–5 — N3, N1, N2, N4 — FIXED (see above)
Item 2 = N3 (G24_C seed), item 3 = N1 (first-sample stamp),
item 4 = N2 (+10080 boot jump), item 5 = N4 (P9/P10 park-down).

### Round-2 item 6 — Company ID, T2/T11, eating, CowBhave — OPEN
Company ID 0xFFFF stays test-only by design (do NOT invent an
ID); a registered ID is needed before field use. T2 (sleep and
average current ≤35 µA, no LED current between blinks, I2C burst
time / effective rate) and T11 stay open bench items. Eating is
still the weak class (0.633 on Grok's 1,000-cow set) and the
shipped tree still transfers poorly to the 21 CowBhave cows
(43% accuracy, 25% rumination) — per-herd re-fit is planned, as
the README already says.

### Corrections found while fixing (not in the review)
1. **ADC polling-mode bug (would have broken every VBAT read on
   hardware).** The fw-2 code called `hal_adc_start(POLLING_MODE)`
   and waited 5 ms for a callback. Reading `adc.c` + the SDK
   polling demo (`adc_poilling_demo.c:258-261`) shows the demo
   sequence is `hal_adc_start(POLLING_MODE)` then
   `hal_adc_value_read(ch)` — the value_read call polls the IRQ
   status and fires the evt_handler synchronously, and
   `hal_adc_start` DISABLES the ADCC NVIC in POLLING_MODE, so a
   callback can never fire. Every VBAT read would have timed out
   (-3) on hardware and the guard would have had NO voltage at
   all. Fixed: `hal_vbat_adc_read_mv()` (`src/hal_phy6252.c:117`)
   now calls `hal_adc_value_read(ADC_CH1)` after the start.
   Recorded in `docs/SDK_NOTES.md` (ADC section). Still needs
   bench verification that the read returns real mV.
2. **SUP_OUT re-check arming bug (found while testing).** The old
   `guard_sup_out_low()` set `s_last_check_ms=0` and cleared
   `s_have_sample` on a trip, so the first post-RADIO_OFF sample
   only armed the timer and recovery cost an extra 60 s
   (inconsistent with the ADC 2-sample path). Changed signature
   to `guard_sup_out_low(bool, uint32_t now_ms)`
   (`src/guard.c:191`): the re-check clock starts at trip time
   and `s_have_sample` stays true, so the +60 s sample IS judged.
   Test: `host/test_app_main.c` Safer P34 section PASS.
3. **Saved-mean test tolerance.** A test check that the saved
   gravity mean stays exactly at G24_C was too strict: the running
   mean legitimately drifts Y 709→708 after 6 windows of
   (0,0,1000) gravity (EMA shift 13). The test now checks a ±2 mg
   neighbourhood. The firmware was right; the test was wrong.

### What is NOT fixed / NOT verified (fw-3)
- Keil build / .hex / map file: impossible on this VM (round-2
  item 1). No binary delivered.
- Chunked flash writes: impossible through this SDK (audit #2).
  The mitigation is rare writes + pre-write gates + deferral.
- Classifier review targets (≥0.85 rum R, ≥0.75 worst 5%) on the
  LOCO protocol: NOT met (0.830 / 0.642). Met only on Grok's
  1,000-virtual-cow protocol (90.8% / 84.1% per Grok's re-review).
- Cold-start day-1 worst 5% ≈ 0 even with the G24_C seed (see
  audit #5(a)) — the first day is degraded; the 24 h wear-in
  stands.
- Bench items (all open): T2 I2C rate, T3 cold-cell, T4 magnet,
  T5 stall drain, T8/T9 range, T10 factory CAL, T11 LED current,
  plus the new P31 high-Z hardware check and the flash/GC
  worst-case measurement (audit #2's required measurement).
- Battery spec (ER14505 vs 18650): Raju's decision awaited
  (audit #4). Do NOT order 200 units from this release.

## FIX_LOG — Grok review, item by item (fix round v4.4-fw-2)

Fix round `v4.4-fw-2`, 2026-12-01. "Test" is the host test that
covers the fix (all PASS in `make run`, exit 0). Bench items stay
open — nothing here claims a bench result. Parts of this round are
superseded by fw-3 (see the fw-3 FIX_LOG above): the +1440 boot
jump is now +10080 (N2), the 150 ms post-TX drop is replaced by
the guard window (audit #3), and the (0,0,1000) defaults are now
G24_C (N3).

### Fix list §6, items 1–9

**1. DW12 scaling (B1, CRITICAL) — FIXED.** `src/dw12.c:104-106`:
`dw12_read_fifo()` shifts each axis right by 4 (arithmetic, on
int16_t); `DW12_LSB_MG_X1000` stays 977 for the shifted value.
`host/prep_host_data.py` emits left-justified counts (×16, clipped
to [-2048, 2047] before the shift); `host/stubs/hal_stub.c` serves
FIFO bursts left-justified. Test: `host/test_shift.c` PASS — cow2
window 752 classifies as rumination WITH the shift and as walking
WITHOUT it (a test that fails without the fix, as asked).

**2. LED polarity (B2, CRITICAL) — FIXED.** New portable
`src/hal_gpio_fast.h/.c:59-78`: `hal_led_init()` (output, off,
retention-registered), `hal_led_on()` = P18 LOW, `hal_led_off()` =
P18 HIGH via `hal_gpio_fast_write` (never `hal_gpio_write`, which
re-runs pin_init). Removed from `src/hal_phy6252.c/.h` (declarations
+ `HAL_LED_ACTIVE_HIGH` define). `src/app_main.c` calls
`hal_led_init()`. Test: `host/test_hal.c` PASS (init HIGH +
retention, on LOW, off HIGH). Bench: LED current between blinks
still open (T11).

**3. Orientation robustness — FIXED (model) / TARGETS NOT MET.**
`src/features.c`: 24 h running gravity mean (Q8, mg×256, EMA per
completed window, shift 13, tau ~22.7 h) as the de-rotation anchor;
stochastic median estimate as the tilt reference; minimal-rotation
de-rotation (Rodrigues, Q14 fixed point) mapping the mean onto
G24_C (`src/collar_cal.h`: (-68, 709, 449) mg, norm 0.8422);
`src/classifier.c`: the quiet-minute reference EMA is DELETED.
`host/gen_tree_s.py` retrains variant S (orig + 8 aug mounts/cow,
roll ±20°, pitch/yaw ±10°, gain ±15%, bias ±20 mg), single tree,
max_depth 6, min_samples_leaf 20, class_weight='balanced' —
75 nodes, depth 6, 38 leaves (`src/tree.h/.c`). Model choice: the
single tree ships because it wins on the review's target metrics
(rotated LOCO rum R 0.830 / worst 5% 0.642 vs forest10 0.822 /
0.535, forest10f 0.827 / 0.610; S2 gains +0.007 rum R / +0.009
worst 5% but loses 4.6 pts accuracy). Measured: unrotated LOCO
0.817 / 0.776 / 0.851, rotated LOCO 0.808 / 0.764 / 0.830 (sim
eval); C pipeline rotated LOCO 0.802 / 0.765 / 0.796 (mounts 0–4).
The review targets (≥0.85 rum R, ≥0.75 worst 5%) are NOT met.
Tests: `host/test_features.c`, `host/check_loco.py`,
`host/test_rotation.c` — all PASS. Two corrections found while
fixing this: (a) the median estimator must update on every 10th
sample (`features.c:189` `GRAV_MEDIAN_SUBSAMPLE 10`, max slew
~0.05 mg/window) — at the per-sample rate it chases posture
bouts (2.78° tilt error, rum R 0.588); subsampled it holds 0.37°
mean / 1.04° p95; (b) `host/prep_host_data.py` wrote `.ref` as the
OLD unsupervised MEDIAN ref, not the stream mean — a ~90 mg
anchor error that biased gnorm by 0.03–0.06 and flipped 71/221
rumination windows at tree node 2; `host/prep_host_data_s.py` now
writes the true stream mean to `.ref` (verified against the .bin
mean to <1 mg). The median is persisted in flash (record v3) so
every boot resumes the converged value; first-boot warm-up is
documented above.

**4. FIFO stall + watchdog (B3, B4) — FIXED.**
`src/app_main.c:386` `collar_fifo_drain()` (reads FIFO_SAMPLES,
caps at 32, retries a failed burst once, feeds the classifier,
feeds the watchdog only if `s_wdt_on`); the tick drains when the
FIFO holds ≥31 samples or no FIFO event arrived for >5 s
(`COLLAR_FIFO_STALL_MS`, `app_main.c:119,433`). Watchdog:
`src/hal_phy6252.c:400-405` `hal_watchdog_start()` (`watchdog_config
(WDG_8S)`) / `hal_watchdog_kick()` (`hal_watchdog_feed()`), verified
from the SDK source. The watchdog is fed ONLY from the drain path,
never from the 10 s tick (a 10 s feeder cannot keep an 8 s
watchdog alive); if a stall lasts >8 s the watchdog resets the
collar first — the backstop, not a bug. Caveat: a mid-burst abort
may have already popped samples, so the retry can duplicate/drop a
few. Tests: `host/test_dw12.c`, `host/test_start_delay.c` PASS.
Bench: magnet reset / cold-cell still open (T3/T4).

**5. Start-up (B5) — FIXED.** New portable `src/start_delay.h/.c`:
FNV-1a hash of BD_ADDR + boot counter, % 10001 → 0–10000 ms.
`src/app_main.c`: `COLLAR_EVT_START` (0x0020, fresh bit);
`collar_Init` builds the initial advert but sets
`hal_adv_enable(0)` BEFORE `hal_gap_start()` and arms the start
event with the delay; the start event takes one guard sample first
(`s_start_pending`); the start completes (tick + watchdog) only
after the sample is judged — so an 8 s watchdog enabled at boot
cannot fire during a 10 s start delay. Test:
`host/test_start_delay.c` PASS (deterministic, in range, MAC- and
boot-sensitive, 100-MAC spread min 178 ms / max 9878 ms, all 10
buckets filled).

**6. Flash (B6) — FIXED.** `src/flash_store.h/.c`: record version 3
(40 bytes: cal offset, sequence, boot_count, gravity mean,
gravity median, low-battery flag; loader rejects v1 AND v2).
`flash_store_should_save()` is true only on boot_count change,
low_battery change, any gravity-mean/median component moving
>20 mg, or 256 minutes elapsed — NO per-minute write.
`src/app_main.c`: boot does sequence += 1440 (uint16; max unsaved
gap 256 min < 1440, so no rollback) and boot_count++;
`collar_minute_done()` saves only when `should_save() &&
guard_flash_allowed()`. GC: `osal_snv_write()` triggers
`hal_fs_garbage_collect()` inline automatically when free space <
len+32 (verified in `osal_snv.c`) — there is NO explicit GC call
for the app to make, and the GC cannot be chunked to ≤2 ms via the
SDK API; the mitigation is the rare-write discipline + the ≥3.33 V
flash latch. Test: `host/test_flash_store.c` PASS (round-trip; CRC
corruption → defaults, rc -3; v1/v2 rejected, rc -2; 300-minute
loop triggers NOTHING before minute 256 — the no-per-minute-write
proof; median-move trigger; note_saved restarts the clock).

**7. Guard robustness (B7, B8, B9) — FIXED except B7-partial (below).**
`src/guard.c`: DOWN transitions need 2 consecutive samples below
the threshold for the SAME target (a more severe sample restarts
the streak); UP transitions need 1 sample. Flash permission is a
separate latch `s_flash_ok` (starts CLEAR; sets ≥3330 mV, clears
<3300 mV; `guard_flash_allowed()` reports the latch, not the
state). Factory cal: new portable `src/factory_cal.h/.c` (parser
for CAL / VER / ?, offset = 3300 − raw, clamped to ±300 mV,
rejected outside); `src/hal_phy6252.c:162-201`
`hal_factory_uart_init/deinit/send/read` (UART0 P9 TX / P10 RX,
115200 baud, RX-event handler → 64-byte ring → OSAL event);
`src/app_main.c` wiring (line buffer, `COLLAR_EVT_CAL_RX` 0x0010
— reuse of the deleted INT1 bit — `COLLAR_EVT_CAL_END` 0x0040,
60 s window from boot, then de-init, zero field power cost);
`src/guard.c:35` `guard_set_cal_offset()` (offset ONLY —
`guard_init()` resets the whole state machine and must not be
called mid-run). The CAL save bypasses the guard gate with a
documented justification (bench supply holds the rail at a known
3.30 V). Bench procedure: power the collar from a 3.30 V bench
supply, connect UART0 (TC2030 J3, P9/P10, 115200 8N1) within 60 s
of boot, send `CAL`, expect `CAL OK offset=±N mV`; `VER` reports
version + offset. The offset is per-unit at the bench, not a
constant. Tests: `host/test_factory_cal.c` PASS,
`host/test_guard.c` PASS (setter section: no state/latch reset,
offset applies to subsequent samples).
**B7 PARTIAL (fw-2; CORRECTED in v4.5-fw-1, A8):** exact +100 ms post-TX sampling is NOT
implementable — no controller adv-end callback exists in the SDK
(verified: `broadcaster.c` only calls `pfnStateChange` on state
changes). **The "no callback exists" claim was WRONG — the
LINK-LAYER API has `LL_EXT_AdvEventNotice` (ll.h:2160-2178) and
v4.5-fw-1 wires it up; see the v4.5-fw-1 FIX_LOG, A8.** Best available: drop guard samples within 150 ms after
the app's last radio touch (`GUARD_IGNORE_AFTER_TX_MS` 50 → 150,
`src/collar.h:73`); the 2-consecutive-sample rule is the real
protection. Recorded as partial, not claimed as the fix.

**8. Power (a9, B12, a5) — FIXED in code; rate unmeasured.**
`src/hal_gpio_fast.c` + `src/i2c_bb.c`: bit-bang SCL/SDA direction
set once, toggled with direct register writes
(`AP_GPIO->swporta_ddr/dr`), no `hal_gpio_pin_init` per edge. The
review understated this: SDK `hal_gpio_pin_init(pin, GPIO_INPUT)`
returns `PPlus_ERR_INVALID_STATE` when the pin is already OUTPUT
(`gpio.c:238`) and does NOT change DDR — so the old release()
silently FAILED on real hardware and the bus wedged after the
first low; the fast path is the real fix, not just a speedup.
`src/i2c_bb.c` splits `i2c_start()` (fresh START, with DDR
re-assert) from `i2c_restart()` (repeated START, no DDR touch —
re-asserting there masked the fall from the previous byte's
trailing `scl_low()` and the slave missed the repeated START).
INT1 removed as a wake source and IRQ (deleted wake enable, IRQ
register, `COLLAR_EVT_INT1`, handler, 500 ms blank, and
`dw12_int1_*` helpers); `dw12_clear_ints()` is kept and called
once after a successful init. `hal_gpio_unused_pulldowns()`:
P0, P15, P20, P33 + P32 (when `!COLLAR_TAMPER_FITTED`) + P34
(when `!COLLAR_VARIANT_SAFER`), input + pull-down; P16/P17
(crystal) left in reset, P2/P3 (SWD) and P9/P10 (UART0) untouched.
(P1/P25/P26/P27 are not bonded out on the PB-03F module.) Tests:
`host/test_hal.c` PASS (I2C release actually releases — regression
test for the old pin_init bug; no pin_init during edges; LED
active-low; pull-downs; crystal/SWD/UART untouched),
`host/test_dw12.c` PASS. **The ≥400 kHz effective rate is still
UNMEASURED — host cannot measure it; T2 scopes it.**

**9. Build hygiene (B13, B15, B16, B17) — FIXED except B17 (by design).**
Deleted `hal_flash_read/write/erase_sector` from
`src/hal_phy6252.c` (implementations + `flash.h` include) and
declarations from `src/hal_phy6252.h` (duplicate SDK symbols,
L6200E). The stub's own `hal_flash_*` in `host/stubs/hal_stub.c`
stays (stub RAM flash, not the deleted wrappers). Float:
`src/features.c:522` sqrt→sqrtf, `:561` atan2→atan2f, double
intermediates → float (numbers unchanged). `src/collar.h:23`
comment fixed ("uses the same numbers" → "uses DIFFERENT numbers",
GPIO_P11 = 7, not 11). `COLLAR_FW_VERSION` bumped to `"v4.4-fw-2"`.
Company ID 0xFFFF: NOT replaced — do NOT invent a registered ID;
kept and flagged test-only in `src/collar.h` and `src/payload.c`;
a registered ID is needed before field use. Keil build log / .hex /
map file: NOT possible on this VM (no Keil, no ARM toolchain —
verified); stated plainly here instead of faked.

**10. Store-and-forward ring — DEFERRED (optional item).** Not
implemented. Reasons: it needs a reserved flash region (none is
defined) and a connectable GAP role / scan-response (a new BLE
surface, large scope, new bench tests); it is only needed if cows
graze up to 500 m from the barn, and the stall-fed deployment
passes with 12 barn gateways. Revisit only if the deployment
changes.

### Bugs by severity (B1–B17)

| Item | Severity | Disposition |
|---|---|---|
| B1 DW12 scaling (no >>4) | CRITICAL | FIXED — fix #1 above |
| B2 LED active-low | CRITICAL | FIXED — fix #2 above |
| B3 INT2 rising-edge-only wake, FIFO stall | HIGH | FIXED — fix #4 above |
| B4 No watchdog | HIGH | FIXED — fix #4 above |
| B5 No random start delay | HIGH | FIXED — fix #5 above |
| B6 Per-minute SNV write | MED | FIXED — fix #6 above |
| B7 Guard samples after TX (app's radio call, not controller TX) | MED | FIXED — controller adv-end notice wired up (A8, v4.5-fw-1): `LL_EXT_AdvEventNotice` posts `COLLAR_EVT_ADV_END` 0x0200 on the real advert end and the app stamps `s_last_radio_ms` on it; the 150 ms drop + 2-sample rule remain as the fallback. Bench T3 must confirm the notice fires for legacy advertising |
| B8 Single-sample transitions, no flash hysteresis | MED | FIXED — fix #7 above |
| B9 No factory-cal offset write path | MED | FIXED — fix #7 above |
| B10 Sequence rollback after reset while LOW | MED | FIXED — boot counter + sequence +10080 (fix #6) + retention-RAM mirror in v4.5-fw-1 (A4): boot takes the circular max of saved+10080 and mirrored+1 |
| B11 Standing-ref EMA drifts toward lying posture | MED | FIXED — replaced by the 24 h mean + median (fix #3) |
| B12 Unused GPIOs float in sleep | MED | FIXED — pull-downs (fix #8) |
| B13 hal_flash_* duplicate SDK symbols | LOW | FIXED — deleted (fix #9) |
| B14 hal_now_ms wrap (~31 days claimed) | LOW | NO CHANGE NEEDED — all time comparisons already use unsigned-difference arithmetic (wrap-safe); hal_now_ms wraps at 2^32 ms (~49.7 days), not 31 days as the review states |
| B15 sqrt/atan2 in double on M0 | LOW | FIXED — sqrtf/atan2f (fix #9) |
| B16 collar.h:23 comment wrong | LOW | FIXED — comment corrected (fix #9) |
| B17 Company ID 0xFFFF test-only | LOW | NOT FIXED BY DESIGN — no invented ID; flagged test-only; a registered ID is needed before field use |

### Change list (a1–a11)

| Item | Review verdict | Disposition |
|---|---|---|
| a1 Reed reset firmware side | PASS | PASS — soft-reset first, clear WAKE_UP_SRC/ALL_INT_SRC, CRC-checked store. The 0.5 s INT1 blank is deleted as moot (INT1 is no longer a wake source, fix #8); the reset path itself is unchanged |
| a2 Radio-off guard | PASS (logic), weak inputs | PASS — logic unchanged; inputs fixed by B7 (150 ms drop), B8 (2-sample rule), B9 (factory cal) |
| a3 Flash only at ≥3.30 V | PASS gating, FAIL write rules | PASS — gating kept; write rules fixed by B6 (rare writes, guard latch) |
| a4 VBAT_ADC path | PASS | PASS — unchanged; ADC callback flow still unverified on hardware (bench) |
| a5 INT1 wake 62.5 mg / 41 s | PARTIAL | PARTIAL → INT1 wake/IRQ REMOVED (fix #8); SLEEP_ON stays 0 (WAKE_UP_THS 0x02 unchanged — the sleep-duration feature is unused now that nothing sleeps on INT1). Classification was never gated on INT1 |
| a6 12.5 Hz / 25 Hz | PASS | PASS — unchanged |
| a7 Activity byte | PASS format, value wrong | PASS — format kept; value fixed by B1 (was 16× high) |
| a8 12-byte payload | PASS | PASS — unchanged; company ID flagged (B17) |
| a9 FIFO burst ≥400 kHz | likely FAIL | FIXED IN CODE — fast path, no pin_init per edge (fix #8); the real rate is UNMEASURED until T2 scopes it |
| a10 10-tree depth-6 forest | DEVIATION | DEVIATION (documented) — single tree ships; it wins on the review's target metrics (see fix #3) and is cheapest on the M0 |
| a11 LED blink ≤2 ms | FAIL | FIXED — by B2 (active-low; blink ≤2 ms on P18, off = HIGH) |

### 1,000-cow test recommendations (§2)

| Recommendation | Review | Now |
|---|---|---|
| 24 h gravity de-rotation of posture features | FAIL | DONE (fix #3) |
| Model trained on rotated mounts | FAIL | DONE (fix #3, 8 aug mounts/cow) |
| Random 0–10 s advert start delay | FAIL | DONE (fix #5) |
| Advert jitter | PASS | PASS (controller default, unchanged) |
| 10 s adverts with per-minute payload | PASS | PASS (unchanged) |
| Optional 24 h store-and-forward | Not implemented | DEFERRED (see item 10 above) |

### Corrections found while fixing (not in the review)

1. **`.ref` was the wrong quantity.** `host/prep_host_data.py`
   wrote `.ref` as the OLD unsupervised MEDIAN ref (median over
   feature-CSV window gravities), not the stream mean the
   de-rotation anchor needs — e.g. cow2 (-30,986,264) mg vs the
   true stream mean (0,938,339) mg, a ~92 mg error. Seeding the
   running mean with it biased gnorm by 0.03–0.06 and flipped
   71/221 rumination windows at tree node 2 (gnorm_y ≤ 0.9037)
   even after the tilt fix. `host/prep_host_data_s.py` now writes
   the true stream mean to `.ref` (verified against the .bin mean
   to <1 mg). The host test seeds the converged mean/median, as it
   does for the median.
2. **`check_loco.py` compared against the wrong reference.** The
   eval's `tree_unrotated` (0.817 / 0.776 / 0.851) trains on orig +
   8 augmented mounts per cow (9× the data); this check trains on
   orig windows only. The fair orig-only sim LOCO is 0.788 / 0.770
   / 0.805 (recomputed 2026-12-01, same hyperparameters and folds;
   the gap was 3 rumination windows: C 175/221 vs sim 178/221).
   `host/check_loco.py` now defaults to the orig-only reference
   and takes `--ref acc,macro,rum` for the rotated run
   (0.801 / 0.764 / 0.805, mounts 0–4, same protocol).
3. **Median estimator rate.** The per-sample stochastic-median
   update chases posture bouts (2.78° tilt error); updating on
   every 10th sample holds 0.37° mean / 1.04° p95 (swept in Python
   by exact replication of the C update). The median is persisted
   in flash (record v3) so the warm-up happens only on first boot.
