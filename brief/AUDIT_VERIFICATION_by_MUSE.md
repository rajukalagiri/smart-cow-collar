# Audit verification — v4.4 firmware + PCB (Muse, 2026-12-02)

Auditor's report (pasted by Raju, Dec 2): "Version 4.4 is not ready for production... Do not manufacture the 200-unit batch yet."
Verified by Muse against the local v4.4-firmware and v4.4-pcb files. Verdict: **all 7 findings CONFIRMED** (one with a material nuance — #4).

## 1. P31 battery divider never returns to high-Z — CONFIRMED, real
- `src/hal_phy6252.c:54-60`: `hal_vbat_en_idle()` calls `hal_gpio_pin_init(p, GPIO_INPUT)` and IGNORES the return value (`(void)` cast).
- `docs/SDK_NOTES.md` (GPIO section): `hal_gpio_pin_init(pin, GPIO_INPUT)` returns `PPlus_ERR_INVALID_STATE` when the pin is already OUTPUT and does NOT change DDR (SDK `gpio.c:238`, read).
- So P31 stays OUTPUT LOW after the first battery read. The firmware's own comment at hal_phy6252.c:57 says "A stuck-LOW P31 draws 1.8 uA."
- Arithmetic confirmed from the netlist/BOM: divider R13 1M + R14 1M = 2 MΩ; 3.6 V / 2 MΩ = **1.8 µA** continuous. Exactly the audit's number.
- The fix round fixed this exact SDK behaviour for the I2C pins (direct DDR in `hal_gpio_fast.c`) but did NOT apply it to P31. Checked the other `hal_gpio_pin_init` calls: IRQ registration (hal_phy6252.c:240) is first-time INPUT, P34/tamper reads are INPUT-only — P31 is the ONLY output→input switch in the code.
- Scale, honestly: 1.8 µA is ~6% of the ~30 µA budget — life ~7.2 yr → ~6.8 yr. Real, must be fixed, not catastrophic.

## 2. Flash-write protection not as documented — CONFIRMED
- Spec (`v4.4-brief/MUSE_v4.4_change_list.md:41`): "Flash writes (only at ≥3.30 V): split into ≤2 ms chunks with ≥50 ms sleep between chunks."
- `src/flash_store.c`: `flash_store_save()` does a single `hal_snv_write(...)` — comment says "Single SNV write." No chunking, no 50 ms sleeps anywhere.
- SDK_NOTES (fix #6) acknowledge GC runs inline inside `osal_snv_write()` and "cannot be chunked to ≤2 ms via the SDK API"; the mitigation is rare writes + the ≥3.33 V flash latch.
- Nuance: the chunking requirement may be unimplementable through this SDK at all — the fix round concluded that. So the open question is whether the mitigation (rare writes + voltage gate) is enough, which only hardware measurement can answer. The audit's required fix (measure worst-case SNV+GC duration/current on hardware) is the right call.

## 3. Battery protection does not track actual BLE TX — CONFIRMED
- `src/app_main.c:60-65` (file header) admits it in the code's own words: "the app cannot know the exact TX instant... the 150 ms drop is the available mitigation."
- `s_last_radio_ms` is stamped on app radio touches (app_main.c:148, 257, 539), not on actual transmissions. No adv-end callback exists in the SDK (verified in `broadcaster.c` during the fix round; recorded as B7-partial).
- P34 SUP_OUT check is polled in the 10 s tick (app_main.c:436-446): `if (COLLAR_VARIANT_SAFER)` read P34 level. A short supervisor event between polls would be missed. (The spec itself says "a SUP_OUT LOW within 50 ms of a TX is a battery-health flag" — the firmware uses 150 ms, stricter, but the timing reference is still the app, not the controller.)

## 4. Battery: ER14505 vs 18650 — CONFIRMED as a fact, with a nuance
- v4.4 uses ER14505: BOM J1 "ER14505 wired cell, hand-fit"; case bay 54.0 × 16.5 vs cell 50.5 × Ø14.5 (FIT_REPORT.md:59); 2,700 mAh nominal, 70% usable = 1,890 mAh (v4-analysis/new-model-design.md §4).
- The original MooSense C2 design did specify an 18650 (workspace design PDF: nRF52840 module, 18650 cell).
- BUT the ER14505 was a DELIBERATE, documented choice in v2, kept through v4.4: the protected Samsung INR18650-30Q was explicitly rejected — "needs a charging operation for 200 collars, DW01/BQ24074, heat ageing at 45 °C, and protected cells are ₹558–705 and out of stock" (new-model-design.md §1.5). No fuel-gauge IC for the same reason (primary cell, never charged).
- So this is NOT a hidden bug — it is a spec decision made under Raju's delegation ("make a best choice for me") that was never separately re-confirmed as a departure from the MooSense 18650 spec. The audit is right that Raju must decide which spec v4.4 satisfies. An 18650 cannot simply be substituted into this board (different size, voltage, needs charging circuitry + a redesign).

## 5. Classifier misses targets — CONFIRMED
- STATUS: rotated LOCO 0.808 / 0.764 / 0.830, worst 5% 0.642; "Review targets (≥0.85 rum R, ≥0.75 worst 5%) NOT met." Muse already verified these numbers from `host/eval_rotated_results_S_loco_balanced.json` (0.808/0.764/0.830, worst 5% 0.642). Host tests passing does not prove field accuracy.

## 6. Target build not completed — CONFIRMED (already known)
- STATUS: "Target build: NOT possible on this VM (no Keil, no ARM...)". No .hex/.bin. No board tested.
- SNV ID 0x80 UNVERIFIED: `src/flash_store.h:8-9` ("no application SNV-ID range is documented in the SDK headers found; confirm 0x80 does not collide"), `src/hal_phy6252.h:226`.
- P16/P17 crystal unconnected: SDK_NOTES #11 — "if advertising never appears after a successful flash, clock configuration is the first suspect."
- ADC callback NEEDS BENCH VERIFICATION: `src/hal_phy6252.c:62-66`.

## 7. PCB and assembly — CONFIRMED
- DRC: 0 violations, 0 unconnected pads (`mfg/DRC_report.txt`). ERC 0/0 (from the v4.4 build verification).
- Q3 tightest clearance exactly 0.15 mm = the DRC minimum (`scripts/design.py:21`: "min pad clearance 0.15 mm, DRC-verified"). Passes DRC because it is exactly AT the limit, not below — at the manufacturing edge, as the audit says.
- LINK1 NOT in `mfg/BOM_JLCPCB.csv` — only in `BOM_full.csv` as "hand-fit (no LCSC #)". Cheapest requires hand-fitting LINK1. Confirmed.
- `COLLAR_VARIANT_SAFER` defaults to 0 = Cheapest (`src/collar.h:101-102`); Safer must be set explicitly. Confirmed.
- Footprints vs physical parts, IP67, breakaway force: untested — true, no hardware exists. GPIO cross-check matches (P11/P14 I2C, P23 ADC, P31 enable, P18 LED, P24 FIFO, P34 supervisor) — verified in the netlist during the earlier B2 check.
- Audit's "12 host tests": matches the 12 test binaries (13th RESULT line is the LOCO check). No discrepancy.

## Bottom line
- The audit is accurate on every finding. The only correction: #4 is a documented design decision awaiting Raju's confirmation, not a defect introduced by accident.
- The new, actionable defect is #1 (P31) — a genuine miss from the fix round, since the same SDK quirk was fixed for I2C but not for P31.
- #2 and #3 are real gaps where the implemented mitigation is weaker than the spec; both need hardware measurement to close.
- Recommendation stands with the audit: do NOT order 200 units from this release. Next step is Raju's call: fix the findings (and decide the battery spec first — ER14505 vs 18650), or hold.
