MUSE v4.4 FIRMWARE — FOLLOW-UP (v4.4-fw-2 review)

The three critical defects are fixed, and all 12 host tests pass. On the 1,000 virtual cows, with the 24 h gravity mean already in place, rumination recall is 90.8% (herd mean) and 84.1% (5th percentile), which meets the ≥85% / ≥75% bar. Estimated average current is about 17 µA (range 15–25 µA), but that is not a bench result.

This is still not ready for a field trial. Please do the following and send it back:

1. Build files (blocks flashing). Send the Keil build log, the .hex and the map file. There is still no target binary in the zip.

2. First-boot gravity (blocks day-1 rumination). The default mean is (0, 0, 1000) mg, with a 22.7 h time-constant. On a cold start, 300 virtual cows with realistic mounts get 46% rumination recall and 0% for the worst 5%. Seed the default mean and median with G24_C (-68, 709, 449) mg, or document that the first 24 h are not scored, and persist as soon as the latch allows.

3. First guard sample can be dropped. collar_refresh_adv() in collar_Init stamps s_last_radio_ms even though advertising is off. If the start delay is 0–~105 ms, the first sample falls inside the 150 ms “ignore after TX” window and is discarded, and advertising starts in default NORMAL with the flash latch clear. Do not stamp s_last_radio_ms when advertising is off, or use a minimum delay of ~200 ms.

4. Sequence rollback if the cell stays below 3.33 V for more than 24 h (the flash latch never sets, so the +1440 boot jump is never saved). Hold the last advertised sequence in RAM and jump far enough on boot, or raise the boot jump to cover a multi-day unsaved gap.

5. After the 60 s factory-cal window, pull P9/P10 down (or otherwise park them). hal_factory_uart_deinit() currently leaves them as they were.

6. Before field use: replace company ID 0xFFFF with a registered Bluetooth company ID. Run T2 (sleep and average current ≤35 µA, no LED current between blinks, I2C burst time / effective rate) and T11. Eating is still the weak class (63% on the 1,000-cow set). The shipped tree still transfers poorly to the 21 CowBhave cows (43% accuracy, 25% rumination) — plan a per-herd re-fit, as the README already says.

B7 (sample 100 ms after the real advert) remains partial; the 150 ms drop plus the 2-sample rule is acceptable if T3 passes. Item 10 (store-and-forward) can stay deferred for a stall-fed barn.

Acceptance still required before a field trial: Keil .hex + map; T2 ≤35 µA with the LED off between blinks; company ID not 0xFFFF; first-boot gravity policy in place (G24_C default or first 24 h not scored).
