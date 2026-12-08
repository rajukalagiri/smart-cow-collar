# Bench test plan — v4.5 collar, first assembled boards

Mapped to the v4.5 brief §8 (T1–T9) plus the fix-round additions
T10 (factory CAL, fix #7), T10b (factory collar ID, fw-4) and T11
(LED current, fix #2), plus the v4.5-fw-1 additions: T3 (adv-end
notice fires once per advert) and T4 (retention mirror survives a
reset), plus the v4.5-fw-2 addition: T5b (dead-accelerometer boot,
R1). **No bench
result is claimed
anywhere in this document** — there is no assembled board yet. Run the
tests in order: T2 first (it decides whether the power budget holds),
then T8, then the rest.

## T1 — Footprints / assembly

- **Check:** every part on the v4.4 BOM sits on its footprint; no
  shorts under the PB-03F module; C8 (the new TX-dip capacitor) and
  Q3/R15 (the new guard transistor + resistor) are fitted; the TC2030
  pads J3 are clean; the reed switch, LED, and battery contacts are
  fitted per variant (Cheapest vs Safer — record which variant each
  board is).
- **Pass:** visual + continuity check clean; board powers up from a
  fresh ER14505 without excess current (see T2's sleep figure as the
  sanity bound).

## T2 — Sleep current, I2C rate, advert interval (the power evidence)

- **Sleep current (PPK2):** collar in steady state, no FIFO activity,
  between adverts. **Pass: ≤ 10 µA sleep; ≤ 35 µA average at 12.5 Hz
  with 10 s adverts** (v4.4 brief §8 / POWER_BUDGET.md). Planning
  figures to compare against: ~30 µA average at 12.5 Hz / 10 s
  adverts (7.2 yr on 1,890 mAh usable); FIFO read ~10 µA at 200 kHz
  effective, ~20 µA at 100 kHz; 400 kHz bit-bang target brings the
  12.5 Hz average to ~31.1 µA vs 36.2 µA under 7.2 µA module sleep.
  If the average is above 35 µA, the first suspects are (a) the I2C
  rate actually achieved (see below) and (b) the module sleep current
  (the guard's 45 ms settle must be a timer sleep, never a busy-wait —
  `app_main.c` uses a timer event; verify the OSAL deep-sleep actually
  engages between events).
- **I2C effective rate (scope):** probe SCL/SDA during a FIFO burst
  read. **Pass: ≥ 400 kHz effective** (the `I2C_BB_HALF_US` constant
  defaults to 1 µs; `WaitUs()` granularity on the real chip decides
  the true rate — adjust the constant on the bench, do not assume
  it). Also confirm the bus idles high and the DW12 ACKs every byte.
- **Advert interval (BLE scanner / sniffer):** measure the real
  interval between adverts. **Pass: 10 s ± 10%.** Which TGAP pair the
  broadcaster path uses (GEN vs LIM discoverable) is UNVERIFIED —
  if the interval is wrong, that is the first place to look
  (`hal_adv_set_interval_ms` sets both pairs).

## T3 — Cold-cell brown-out

- **Check:** series resistor 300 Ω (per the v4.4 brief) in the battery
  path, cold cell (fridge-cold ER14505, or a cell at the low end of
  its voltage range), collar advertising. **Pass:** no brown-out reset
  during TX — the collar keeps advertising, the guard does not
  spuriously trip to RADIO_OFF, and the LED / advert sequence does
  not restart. Record the lowest VBAT at which the collar still
  advertises. Note the honest limit: the guard samples resting
  voltage and cannot see in-pulse sag (sim §4.3); C8 cuts the advert
  dip from 0.339 V to 0.195 V nominal in the sim — confirm the dip
  on the scope if you can. **v4.5-fw-1 (A8):** confirm the
  controller adv-end notice fires once per advert for LEGACY
  advertising — the header (`ll.h:2160-2178`) says
  `LL_EXT_AdvEventNotice` posts the event "whenever a Adv event
  ends", but that alone does not prove it fires for legacy
  advertising. On the bench, watch that a guard sub-sample taken
  within 150 ms of the real advert end is dropped as `tx_recent`
  (the app stamps `s_last_radio_ms` on `COLLAR_EVT_ADV_END`);
  if the notice never fires, the firmware still works (the
  app-side stamp is the fallback) but the accuracy gain is lost —
  record which it is.

## T4 — Magnet reset (reed switch)

- **Check:** bring a magnet to the reed switch 20 times.
  **Pass: 20/20 resets, each ≤ 100 ms** (v4.4 brief §8). After each
  reset the collar resumes via the random 0–10 s start delay, takes
  one guard sample, and only then enables advertising (fix #5).
  **STALE in the old plan: the 500 ms INT1 blank and
  `dw12_int1_ignored()` are DELETED (fix #8) — INT1 is no longer a
  wake source or IRQ, so there is nothing to blank; verify the
  reset path (delay → guard sample → advertising) instead, then
  clear WAKE_UP_SRC + ALL_INT_SRC and resume normal operation.**
  A reset must not corrupt the SNV store (sequence counter + cal
  offset + boot counter survive — check the sequence continues, it
  does not restart at 0; it jumps +10080 on every boot from the
  saved sequence (fix #6, fw-3) OR takes the retention-RAM mirror
  +1 if that is larger (v4.5-fw-1, A4). **v4.5-fw-1 (A4):** after
  the collar has run ≥1 minute on a healthy rail (so the mirror
  holds the live sequence), reset it repeatedly with no runtime
  between resets and confirm the sequence advances by 1 per reset,
  not +10080 — if it jumps +10080 every time, the mirror is not
  surviving the reset (check the Keil scatter file marks the
  RETAIN_SEQ region UNINIT, see BUILD.md step 7).

## T5 — Wake (INT2 FIFO watermark) + stall drain

- **Check:** shake / tilt the board to fill the FIFO past the
  watermark (FTH 31), confirm the collar wakes on INT2 (P24), burst
  reads, and classifies. **Pass:** every watermark wake produces a
  FIFO burst read and a classified window; no window is lost when
  the collar is shaken continuously for a minute. **Stall case
  (fix #4):** block one FIFO read (or hold INT2 high) and confirm
  the 10 s tick still drains the FIFO when it holds ≥31 samples or
  no FIFO event arrived for >5 s, and the watchdog (8 s) resets the
  collar only if the stall outlasts it. **STALE in the old plan:
  the INT1-gating language is gone — INT1 is removed as a wake
  source/IRQ (fix #8) and classification is never gated on it;
  the 40.96 s sleep-duration check is DELETED, not corrected —
  the true SLEEP_DUR=1 duration at 12.5 Hz is 42.24 s
  ((16+512×1)/12.5, DS11811 Rev 8 Table 71: default 0000 =
  16/ODR, 1 LSB = 512/ODR), but SLEEP_ON is 0 so the duration
  does nothing and there is no sleep-duration readback to test
  (v4.5-fw-1, B1 option (b)).** Liveness is proven by the
  advancing sequence + activity byte, not by a motion interrupt.

## T5b — Dead-accelerometer boot (R1, v4.5-fw-2)

- **Check:** boot a collar with the accelerometer unresponsive
  (U2 not fitted, or a faulty part / broken bus). **Pass:** the
  advert stays present continuously for 60 s+ with no reset —
  watch it with a phone BLE scanner. The sequence must NOT jump
  +10080 repeatedly: repeated +10080 jumps mean the collar is
  reboot-looping (the old bug — the 8 s watchdog fired before
  the 10 s tick retry). Once the accelerometer answers (refit /
  replace U2, or repair the bus), normal operation resumes: the
  watchdog starts, windows classify, and the sequence advances
  once a minute. The host test covers the same behaviour
  (`host/test_app_main.c`, R1 section); this bench check proves
  it on hardware.

## T6 — IP67 (enclosure)

- **Check:** assembled collar in its enclosure, dust + water
  immersion per the enclosure's IP67 claim. **Pass:** no water ingress
  at the TC2030 opening / battery cap / reed area; collar still
  advertises after the test. (Enclosure-dependent — the firmware
  cannot help here; record the enclosure revision tested.)

## T7 — Breakaway (collar strap)

- **Check:** the breakaway releases at the specified force.
  **Pass:** releases cleanly without damaging the board or the
  battery contacts; the collar keeps working after re-assembly.
  (Mechanical — firmware N/A.)

## T8 — BLE range

- **Check:** phone / scanner at 30 m, line of sight, collar
  advertising at 10 s. **Pass: ≥ 95% of adverts received at ≥ 30 m**
  (v4.4 brief §8). Also record the received signal strength and
  whether the advert decodes (see T9). If the range is short, the
  first suspects are the module antenna keep-out / enclosure, not the
  firmware (the firmware sets no TX power — record the stack default
  in the bench log).

## T9 — Payload decode

- **Check:** capture a raw advert with a BLE scanner app or sniffer.
  **Pass:** the advert is exactly 21 bytes — `02 01 06` (Flags) +
  `11 FF FF FF` (MSD: length 0x11, type 0xFF, company ID 0xFFFF) +
  the 2-byte collar ID little-endian (adv[7..8]; 0x00 0x00 means
  "unset" — the collar has never been assigned an ID) + the 12-byte
  payload (adv[9..20]) — and the payload decodes per README §3.4:
  bytes 0–3 eat/rum/rest/walk seconds (sum 60), 4–6 posture X/Y/Z
  int8 × 0.01 g, 7 activity (4 mg steps, 255 = ≥ 1,020 mg), 8
  temperature (°C, trend-only — **v4.5-fw-1, B8: the temperature
  byte is OUT_T 0x26, 8-bit, 1 °C/LSB, 0 LSB = 25 °C, i.e.
  `dw12_read_temp_c` = 25 + int8; the spec's old 0Dh/0Eh 12-bit
  pair was a different register pair and is corrected in the
  v4.5 spec §2.3**), 9 battery (10 mV above 2.5 V),
  10–11 sequence little-endian, incrementing by 1 per minute.
  Cross-check the class seconds against the collar's actual motion
  (e.g. hold still a minute → resting ≈ 60). **Note:** 0xFFFF is a
  test company ID; the production ID must be registered before any
  field deployment.

## T10 — Factory calibration (UART0, fix #7)

- **Check:** power the collar from a 3.30 V bench supply (stable,
  known rail). Within 60 s of boot, connect UART0 (TC2030 J3, P9
  TX / P10 RX, 115200 8N1) and send `CAL` (case-insensitive,
  trailing whitespace ignored). **Pass:** the collar replies
  `CAL OK offset=±N mV` with |N| ≤ 300, the offset is stored in
  SNV, and a later `VER` reports the same offset and the firmware
  version. Confirm a subsequent guard sample reads ≈ 3.30 V
  (within ~10 mV of the bench supply) with the offset applied, and
  that the offset survives a reboot (read it back with `VER`
  after a power cycle). **Also verify the RX-event flow itself**
  (bytes arriving via the UART0 RX handler and posting the app
  OSAL event) — it was read from `uart.h`, never run. Note: the
  60 s window de-initialises the UART after expiry; if the window
  is missed, reboot and retry. `CAL` with |offset| > 300 mV is
  rejected (`CAL REJECT ...`) and must not change the stored
  offset.

## T10b — Factory collar ID (UART0, fix round v4.4-fw-4)

- **Check:** same UART0 path and 60 s window as T10. Send
  `ID 42` (case-insensitive, trailing whitespace ignored).
  **Pass:** the collar replies `ID OK 42`, a later `VER` reports
  `id=42`, and the ID survives a reboot (read it back with `VER`
  after a power cycle). Then capture the advert (T9): the ID bytes
  at adv[7..8] read `2A 00` and the advert is 21 bytes — the ID is
  on air immediately after `ID OK` (v4.5-fw-2, R5a), so capture
  it at once, no need to wait a minute. **Reject
  cases:** `ID 0` replies `ID REJECT use ID 1..300` and must not change the
  stored ID; `ID 301` replies `ID REJECT use ID 1..300` and must not change
  it either — confirm with `VER` after each. **Unset check:** a
  collar that has never been assigned an ID advertises
  `00 00` at adv[7..8] and still advertises every 10 s. Note: the
  ID is a property of the DEVICE, not the cow — the collar-ID to
  cow mapping lives on the Pi / in the dairy app, and the collar
  is never re-flashed for a reassignment. At assembly, print the
  ID on the collar's case as a per-device label (the shared case
  design cannot carry a per-collar number).

## T11 — LED current between blinks (fix #2)

- **Check:** with the collar advertising, measure the current
  through D1 / R4 (or the collar's total sleep current) in the
  interval between the per-minute LED blinks. **Pass: ~0 mA
  between blinks** — the LED is active-low, so P18 must sit HIGH
  (or high-Z) when the LED is off; any steady ~1.7 mA between
  blinks means the polarity fix did not take (the old bug lit the
  LED continuously, ~0.13 yr of life). Confirm the blink itself is
  ≤ 2 ms and that the LED turns on (P18 LOW) only during it.

## Bench log

For every board tested, record: board variant (Cheapest/Safer),
battery cell (fresh/used, voltage), firmware build (Keil version,
`COLLAR_VARIANT_SAFER`, ODR), programmer used, and the measured
numbers for T2/T3/T8/T9. The numbers in POWER_BUDGET.md are planning
figures, not measurements — replace them with the bench numbers once
T2/T3 are run.
