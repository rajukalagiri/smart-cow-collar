# MUSE v4.5 change list — Smart Cow Collar (v4.4 design + v4.5 amendments)

**v4.5 amendments (2026-12-03, fix round v4.5-fw-1, Grok round-3
list):** this file was `MUSE_v4.4_change_list.md`, renamed for
v4.5. The v4.4 design below is unchanged; the v4.5 amendments are
applied inline and marked **(v4.5)**: B1 sleep-duration claim
dropped (42.24 s arithmetic, SLEEP_ON=0, T5 rewritten); B2
left-justified §2.2 sentence; B3 LED active-low in the pin map;
B4 C1525 stock re-checked live 2026-12-03 (InStock, Basic);
B5 single depth-6 tree (not the 10-tree forest); B6 one lifetime
assumption set (worst case 3.7 yr); B7 one FX rate ₹93/$ dated
28 Nov 2026; B8 temperature = OUT_T 0x26, 8-bit. See
`ROUND3_ASSESSMENT_by_MUSE.md` for the assessment and the
firmware README FIX_LOG (v4.5-fw-1) for the firmware changes.

**Prompt for MUSE (paste as-is):**
MUSE, please produce the v4.5 Smart Cow Collar from your v4.4 board (36 × 30 mm, 2-layer, 1.0 mm, PB-03F + LIS2DW12 + ER14505, Cheapest and Safer variants). v4.5 keeps the v4.4 design and applies the eight amendments in the v4.5 note above: drop the sleep-duration claim (SLEEP_DUR=1 is 42.24 s but SLEEP_ON is 0 so it does nothing); add the left-justified §2.2 sentence; mark the LED active-low in the pin map; keep C1525 (live-checked InStock, Basic, 2026-12-03) with C60474 as the fallback; ship the single depth-6 tree; use the one lifetime assumption set in POWER_BUDGET.md (worst case 3.7 yr); use one FX rate ₹93/$ dated 28 Nov 2026; temperature is OUT_T 0x26, 8-bit. Run ERC/DRC and return the deliverables in §7. Don't order anything. Mark every number you didn't measure as an estimate. If anything here conflicts with a datasheet, tell me rather than guessing.

---

## 0. Why (v4.3 simulation summary, 30 Nov 2026, ngspice + Zenodo cow data)
- No TPS3839: a cold or high-ESR ER14505 (3.0 V, 300 Ω) dips to **2.66 V** on a 10 mA / 2 ms advert (**2.41 V** with X5R DC-bias derating), below the PB-03F 2.7 V rating. An estimated flash write (6 mA / 10 ms) dips to 1.80–2.20 V, close to the PHY6252 UVLO (1.63–1.69 V). The v4.3 guard (radio off < 2.90 V, flash off < 3.10 V) reads the *resting* voltage, so it acts too late.
- A second 47 µF cuts the 300 Ω advert dip from 0.33 to 0.19 V (nominal caps) and from 0.59 to 0.34 V (derated caps).
- Reed power-cycle: with no bleed, the 57 µF only drains through the module, so the magnet must be held **~26 s** (3 µA sleep) before VDD reaches UVLO. A 2–10 s swipe dips VDD and recovers without a reset. A 2N7002 + 1 kΩ bleed resets in **46 ms**.
- Wake gating: at 62.5 mg with a 41 s sleep, **46% of rumination bouts** look asleep, and gating classification on it cuts rumination recall from 87% to 29%.
- "Sleep after ~30 s" cannot be set at 12.5 Hz. **(v4.5, B1):**
  SLEEP_DUR steps are (16+512n)/ODR — DS11811 Rev 8 Table 71:
  default 0000 = 16/ODR, 1 LSB = 512/ODR — so SLEEP_DUR=1 at
  12.5 Hz is **42.24 s** (the old "40.96 s" omitted the 16/ODR
  base). And SLEEP_ON is 0, so the sleep duration does nothing:
  the sleep-duration claim is DROPPED (option (b) of the
  assessment) and T5 is rewritten without it.
- Activity byte (VeDBA × 2 mg, max 510 mg) clips in 4.1% of 10 s windows (p99 937 mg).
- **(v4.5, B5):** Classifier at 12.5 Hz, **single depth-6 tree**:
  79.6% acc / 0.772 macro F1 / rumination R 0.810 (held-out LOCO,
  12.5 Hz, 10 s, adults) vs the 10-tree depth-6 forest 80.9% /
  0.773 / rum R 0.706 — the tree wins on rumination recall and is
  simpler, so the tree ships. Shipped retrained tree LOCO
  0.817/0.776/0.851 unrotated, 0.808/0.764/0.830 rotated, worst
  5% 0.642. Battery life at default settings is 7.2 yr; the worst
  stack is **3.7 yr** (25 Hz / 2 s adverts — the one assumption
  set in POWER_BUDGET.md, B6; the old "2.1 yr" is not this
  budget's number). Both pass the 12-month target.

## 1. Hardware changes (both variants unless stated)

| # | Change | Ref | Value / part | LCSC | Type | Net / placement |
|---|---|---|---|---|---|---|
| H1 | **Second 47 µF on VDD** | **C8 (new)** | 47 µF 6.3 V X5R 0805, Samsung CL21A476MQYNNNE (same part as C1) | **C16780** | Basic (already in BOM) | VDD to GND, beside C1, as close to U1 pin 8 (VDD) / pin 15 (GND) as possible, with short wide traces and 2 GND vias. Total VDD bulk ≈104 µF nominal |
| H2 | **Fast magnet-reset bleed FET** | **Q3 (new)** | 2N7002 N-MOSFET SOT-23 (60 V, Vgs(th) 1–2.5 V) | **C8545** | Basic (new unique part, the only one) | Pin 1 G → **/Q2_G**; pin 2 S → **GND**; pin 3 D → new net **/VDD_BLEED** |
| H3 | **Bleed resistor** | **R15 (new)** | 1 kΩ 1% 0402 (same part as R4) | **C11702** | Basic (already in BOM) | **/VDD** to **/VDD_BLEED** |
| H4 | **PCB finish ENIG** | — | ENIG (1 U"), not HASL or "None" | — | — | The v4.3 job file says finish "None". The 2 × 2 mm LGA-12 (LIS2DW12) and the PB-03F castellations need a flat finish |
| H5 | **LINK1 note** | LINK1 | 0R 0402 jumper (Yageo RC0402JR-070RL) | **No LCSC number found** | hand-fit | Cheapest: fit LINK1 (VBAT_SW → VDD). Either replace it with a **copper trace bridge in the layout** (preferred: zero parts, no hand-fit) or hand-solder a 0R or a wire. Safer: LINK1 DNP, Q1 AO3401A C15127 + R1 100k C25741 fitted. Never fit both, or the reverse-polarity protection is bypassed |
| H6 | **Capacitor part numbers (MUSE's are correct)** | C7; C3–C5 (C6 DNP) | 10 nF 50 V X7R 0402 CL05B103KB5NNNC; 100 nF 16 V X7R 0402 CL05B104KO5NNNC | **C15195; C1525** | both Basic | Keep these. Don't revert to C1524 / C60474 (Extended) from the earlier briefs. **(v4.5, B4):** C1525 re-checked live 2026-12-03 — JLCPCB part page: CL05B104KO5NNNC, Basic, PCBA Type "Economic and Standard", Availability: **InStock**, from $0.0021; corroborated by third-party snapshots (tscircuit 2026-11-07 official JLC API: 26,574,876 in stock, can_purchase true, is_basic true; cartercole 2026-11-13: 31,892,084). The 28 Nov "out of stock" finding could not be found in the v4.5 files; `pcb/mfg/BOM_full.csv` says C1525 "VERIFIED Basic on JLCPCB 30 Nov 2026". C1525 stays the design part; Yageo C60474 stays documented as the drop-in fallback (Extended) if C1525 ever goes out of stock. Re-check at order time (stock changes daily) |

**How the reset bleed works (net check):** /Q2_G already joins Q2 pin 1, R9 (1 MΩ to GND) and SW1 pin 1. With the reed **open**, R9 holds /Q2_G at 0 V, so Q2 (P-FET) is ON and Q3 is OFF, drawing 0 µA (2N7002 IDSS is nA at 3.6 V). With the reed **closed** (magnet), /Q2_G is at VBAT_RAW (3.0–3.6 V), so Q2 turns OFF and isolates the cell, and Q3 turns ON and discharges VDD through R15. VDD reaches below UVLO 1.63 V in ~46 ms (sim), and the module resets cleanly on release. Cell draw while the magnet is held stays 3.6 µA (R9 only). The Q3 gate adds ~25–50 pF to /Q2_G, so Q2's turn-on stays ≈1 ms.

**PB-03F pin check:** H1–H3 use **no PB-03F GPIO**. They connect only to VDD (U1 pin 8), GND (U1 pin 15) and /Q2_G (which isn't connected to U1). The v4.3 pin map is unchanged: P7 (pin 4) ACC_INT1, P24 (pin 20) ACC_INT2, P23 (pin 19) VBAT_ADC, P31 (pin 3) VBAT_EN, P18 (pin 11) LED **(active-low: on = P18 LOW — v4.5, B3)**, P11/P14 (pins 2/7) SCL/SDA, P32 (pin 5) TAMPER (DNP), P34 (pin 13) SUP_OUT (Safer) / NC, P0/P15/P20/P33/P16/P17 NC, SWD P2/P3 (pins 16/17), UART P10/P9 (pins 21/22). Keep the antenna overhang and keep-out. If the 0805 and SOT-23 don't fit at 36 × 30 mm, report it. Q3/R15 may go on the bottom side only if JLC two-sided assembly cost is quoted, so prefer the top.

## 2. Firmware changes

### 2.1 Battery guard (Cheapest: the only brown-out protection; Safer: in addition to the TPS3839)
1. Measurement: set P31 (VBAT_EN) LOW, **sleep** (not busy-wait) for **45 ms** with P31 held LOW in GPIO retention, wake, read P23 in the **ADC attenuated/AUTO range** (VBAT_ADC is 1.5–1.8 V and idles at VDD), then set P31 high-Z. A busy-wait costs +13.5 µA at 10 s adverts.
2. Calibrate once per unit at 3.30 V on the bench (divider ±0.5% = ±18 mV, plus ADC gain error). Store the offset.
3. Thresholds (on the resting reading, after ≥50 ms with no TX or flash activity):
   - **≥ 3.30 V:** normal. Flash writes allowed.
   - **< 3.30 V:** set the low-battery flag in the payload. **No flash writes.**
   - **< 3.05 V:** **radio off**, deep sleep, re-check every **60 s** (not hourly), resume above 3.10 V (50 mV hysteresis).
4. Flash writes (only at ≥3.30 V): split into **≤2 ms chunks** with **≥50 ms sleep** between chunks, so each chunk dips no more than an advert. Write rarely (config and counters only, not a data log).
5. Ignore any VBAT sample taken within 50 ms after TX.
6. Safer: a SUP_OUT LOW within 50 ms of a TX is a battery-health flag, not a reset.

### 2.2 Accelerometer (LIS2DW12): continuous sampling, wake not gating classification
- **Sample continuously** at 12.5 Hz: FIFO watermark on INT2 → burst read → features → classification on every 10 s window. **Never gate FIFO reads or classification on INT1 / the sleep state.** INT1 is a motion/"alive" flag and the optional storage wake only.
- **(v4.5, B2): the LIS2DW12 accelerometer data is 12-bit
  LEFT-JUSTIFIED in the 16-bit output registers** — the raw 16-bit
  value must be arithmetic-shifted right by 4 (`>>4`) to get the
  12-bit sample (the low 4 bits are not data). The firmware does
  this (`dw12.c`); the host test `host/test_shift.c` proves it
  end to end (cow2 w752: rumination WITH the shift, walking
  WITHOUT).
- Register values legal at 12.5 Hz (bench-verify against DS11811):

| Register | Addr | Value | Meaning |
|---|---|---|---|
| CTRL1 | 20h | **0x20** | ODR 0010 = 12.5 Hz, MODE 00 Low-Power, LP_MODE 00 = LP1 (25 Hz flag: 0x30) |
| CTRL6 | 25h | **0x00** | ±2 g, BW ODR/2, FDS 0, **LOW_NOISE 0** |
| CTRL4_INT1_PAD_CTRL | 23h | **0x20** | INT1_WU (wake-up on INT1 → P7) |
| CTRL5_INT2_PAD_CTRL | 24h | **0x02** | INT2_FTH (FIFO threshold on INT2 → P24) |
| FIFO_CTRL | 2Eh | **0xDF** | continuous mode (110), FTH = 31 |
| WAKE_UP_THS | 34h | **0x02** | WK_THS = 2 → **62.5 mg** (1 LSB = FS/64 = 31.25 mg), SLEEP_ON 0. Storage mode: 0x42 |
| WAKE_UP_DUR | 35h | **0x01** | WAKE_DUR 0 (1 sample), **SLEEP_DUR = 1 → (16+512)/ODR = 42.24 s** at 12.5 Hz (DS11811 Rev 8 Table 71: default 0000 = 16/ODR, 1 LSB = 512/ODR; the old "40.96 s" omitted the 16/ODR base). **(v4.5, B1): SLEEP_ON is 0, so the sleep duration does nothing — the sleep-duration claim is dropped and T5 no longer tests a readback** |
| CTRL7 | 3Fh | **0x20** | INTERRUPTS_ENABLE |
- On the v4.3 sim: 62.5 mg / 41 s gives 14.9 wakes/h, 81% awake duty and 0 false wakes in 10 min still. Bench-tune with T5. If anything is ever gated, use 31 mg / SLEEP_DUR 2 (82 s), which missed 0% of rumination bouts.
- 0.5 s power-up blank: ignore INT1 for 500 ms after POR / reed reset, then read WAKE_UP_SRC (38h) and ALL_INT_SRC (3Bh) to clear. After every reset, soft-reset the LIS2DW12 (CTRL2 bit 6 SOFT_RESET) before configuring it.

### 2.3 Payload (12 bytes per minute, unchanged layout)
- Byte 7 **activity = mean VeDBA in 4 mg steps** (0–1,020 mg, saturate at 255). Was 2 mg (it clipped 4.1% of windows).
- Byte 8 **temperature = LIS2DW12 OUT_T 0x26**, 8-bit, 1 °C/LSB,
  0 LSB = 25 °C, as °C int8. **Trend only.** It reads die
  temperature with an uncalibrated offset of up to ±15 °C
  (datasheet), so don't use it for alarms or absolute °C without
  a per-unit calibration. **(v4.5, B8): 0x26 is the one
  temperature source** — the old "0Dh/0Eh, 12-bit, 16 LSB/°C"
  was a different register pair (OUT_T_L/OUT_T_H), not the
  temperature output. 0x26 is the implemented and host-tested
  behaviour (`host/test_dw12.c`: 0x05 → 30 °C, 0xFF → 24 °C;
  `dw12_read_temp_c` = 25 + int8); datasheet §8.10 documents
  OUT_T as THE temperature output; the payload byte is int8 °C
  trend-only, so 1 °C/LSB is ample.
- Other bytes unchanged: eat/rum/rest/walk seconds, posture X/Y/Z int8 × 0.01 g, battery 10 mV above 2.5 V, sequence 2 B.

### 2.4 Unchanged from v4.3
12.5 Hz default (25 Hz flag), 10 s adverts (2 s option), **(v4.5,
B5) on-collar single depth-6 tree on 10 s windows** (not the
10-tree forest — the tree wins on rumination recall, 0.810 vs
0.706, and is simpler), FIFO burst at ≥400 kHz effective
bit-bang, single LED blink ≤2 ms **(active-low: on = P18 LOW —
v4.5, B3)**.

## 3. BOM (v4.4, JLC SMT parts)

| Designator | Value | Footprint | LCSC | Type | Variant |
|---|---|---|---|---|---|
| C1, **C8** | 47 µF 6.3 V X5R | 0805 | C16780 | Basic | both (**C8 new**) |
| C2 | 10 µF 10 V X5R | 0603 | C19702 | Basic | both |
| C3, C4, C5 | 100 nF X7R | 0402 | C1525 | Basic | both |
| C7 | 10 nF X7R | 0402 | C15195 | Basic | both |
| D1 | red LED | 0603 | C2286 | Basic | both |
| Q2 | AO3401A | SOT-23 | C15127 | Basic | both |
| **Q3** | **2N7002** | SOT-23 | **C8545** | Basic | both (**new**) |
| R2, R3 | 10k 1% | 0402 | C25744 | Basic | both |
| R4, **R15** | 1k 1% | 0402 | C11702 | Basic | both (**R15 new**) |
| R9, R13, R14 | 1M 1% | 0402 | C26083 | Basic | both |
| SW1 | reed 59170-1-S-00-D | SMD | C315909 | Extended | both |
| U1 | PB-03F | module | C2980027 | Extended (Standard only) | both |
| U2 | LIS2DW12TR | LGA-12 2×2 | C189624 | Extended (Standard only) | both |
| U6 | TPS3839K33DBZR | SOT-23 | C96333 | Extended | **Safer only** |
| Q1, R1 | AO3401A, 100k | SOT-23, 0402 | C15127, C25741 | Basic | **Safer only** (LINK1 DNP) |
| LINK1 | 0R (or copper bridge) | 0402 | none | hand-fit | **Cheapest only** |
| C6, R8, J2 | tamper | — | C1525, C26083 | — | DNP |
| J1 | ER14505 wire pads | — | — | hand-fit | both |

## 4. BOM delta and costs (same method as cost43_100.py: JLC Standard PCBA, DHL, 43.96% duty, ₹2,100 clearance, **₹93/$ dated 28 Nov 2026 (v4.5, B7 — one FX rate; the v4.4 files used undated ₹92.3)**, ASA case ₹210, IndiaMART ER14505, strap/buckle/extras)

**Delta per collar vs v4.3:**

| Item | $/board | ₹ landed/collar (100) | ₹ landed/collar (200) | Source |
|---|---|---|---|---|
| C8 47 µF C16780 | 0.1021 | 13.7 | 13.7 | jlcsearch LCSC price (Nov 2026); ₹ at 93/$ (v4.5) |
| Q3 2N7002 C8545 | 0.0173 | 2.3 | 2.3 | jlcsearch LCSC price |
| R15 1k C11702 | 0.0013 | 0.2 | 0.2 | jlcsearch LCSC price |
| +1 unique part fee | $1.53/order | 2.0 | 1.0 | JLC fee table |
| ENIG surcharge | $20 / $30 per order | 26.8 | 20.1 | **estimate**. Confirm in the JLC quote. (v4.5: $20×1.4396×93/100 = ₹26.8; $30×1.4396×93/200 = ₹20.1) |
| **Total delta** | | **≈ +₹45** | **≈ +₹37** | |

**Per-collar landed in Telangana (JLC Standard PCBA):**

| Variant | 100 qty /collar | ×100 | net of GST credit /collar | 200 qty /collar | ×200 | net of GST /collar |
|---|---|---|---|---|---|---|
| **Cheapest v4.5** | **₹1,232** | ₹1,23,200 | **₹1,058** | **₹1,133** | ₹2,26,600 | **₹972** |
| **Safer v4.5** | **₹1,431** | ₹1,43,100 | **₹1,225** | **₹1,328** | ₹2,65,600 | **₹1,138** |
| (v4.3 Cheapest / Safer, for reference) | ₹1,183 / ₹1,380 | | ₹1,020 / ₹1,188 | ₹1,091 / ₹1,286 | | ₹940 / ₹1,106 |

**(v4.5, B7):** the gross per-collar totals are recomputed from
the ₹93/$ rate by scaling the PCBA share ×93/92.3 (Cheapest
₹702→₹707 @100, ₹603→₹608 @200; Safer ₹795→₹801 @100,
₹693→₹698 @200); the ×100/×200 columns are per-collar × qty.
**The net-of-GST columns are NOT recomputed** — they are the
v4.4 values (₹92.3 basis) and are stale: the GST-credit split is
not documented in recomputable form (the credit/PCBA-share ratio
differs @100 vs @200, so it is not proportional) — re-derive the
net-of-GST figures at order time. `cost43_100.py` does not exist,
so this table cannot be regenerated from a script.

PCBA share per board (100/200): Cheapest ₹707/₹608, Safer ₹801/₹698. Case ₹210; extras (cell, strap/buckle, gasket, vent, screws) ₹315 Cheapest / ₹420 Safer. Live parts: LCSC prices above. Estimates: ENIG surcharge, DHL, clearance, case and extras (as in v4.3). JLC Economic is not orderable (U1/U2 are Standard only).

## 5. Unchanged from v4.3
Board 36 × 30 mm, 2-layer, 1.0 mm FR-4, 4 × M2; 2-part ASA case 58 × 68 mm (re-check clearance over C8/Q3/R15 if they sit under the lid boss); gasket, vent and light pipe; payload layout; reed position.

## 6. Notes for MUSE
- Update POWER_BUDGET.md: Q3/R15 add 0 µA with the reed open. The guard sleeps during the 45 ms settle (+≈0.1 µA, not +13.5 µA). Re-state the 12.5 Hz / 25 Hz / 2 s totals.
- **(v4.5, B6):** POWER_BUDGET.md now has one canonical assumption set (1,890 mAh usable; ≈30 µA default / 7.2 yr, ≈40.4 µA @25 Hz/10 s / 5.3 yr, ≈58 µA @25 Hz/2 s / 3.7 yr; every figure labelled [datasheet]/[estimate]/[brief]; T2 target ≤35 µA average @12.5 Hz/10 s). The brief §0 "worst stack is 2.1 yr" and Grok's "17 µA (range 15–25 µA)" are NOT this budget's numbers (worst case is 3.7 yr at 25 Hz/2 s).
- Update README/STATUS: v4.3 correction 7 ("guard blindness") is addressed by the new thresholds, C8, and chunked flash writes. Bench T7 is still the evidence.

## 7. Deliverables MUSE must return
1. KiCad project (sch, pcb, pro, netlist) with C8, Q3, R15 and /VDD_BLEED, and LINK1 as a copper bridge or a 0R footprint.
2. ERC and DRC reports (0 errors; explain any warnings).
3. Gerbers + drill (zip), BOM_JLCPCB.csv, CPL_JLCPCB.csv (Cheapest and Safer), and a job note saying **ENIG**.
4. 2-part case STEP + STL (re-checked fit report).
5. POWER_BUDGET.md (v4.4).
6. README.md with the pin map, register table (§2.2), guard (§2.1), payload (§2.3), and a change log v4.3 → v4.4.
7. 2D/3D renders and the board size confirmation.

## 8. Acceptance tests (on 3–5 assembled boards before ordering 100/200)

| # | Test | Pass criteria |
|---|---|---|
| T1 | Footprint 1:1 print | PB-03F, LIS2DW12, reed, the 0805s and SOT-23s match the printed pads |
| T2 | **Bench sleep current** (PPK2) | Sleep, no advert: ≤10 µA. Average at 12.5 Hz with 10 s adverts: ≤35 µA. Report the PHY6252 deep-sleep current, the FIFO burst time and current, and the guard wake time |
| T3 | **Cold-cell brown-out** | Bench supply with a **300 Ω series resistor** (simulates a cold/old ER14505), ramp 3.6 → 2.5 V, 10 mA / 2 ms TX + flash chunks. VDD never < 2.7 V while the radio is on; low-battery flag below 3.30 V; no flash write below 3.30 V; radio off below 3.05 V; resumes above 3.10 V; 0 flash corruptions over 100 cycles. Also a real ER14505 at 0 °C (fridge) if possible |
| T4 | **Magnet reset time** | Magnet on the reed for 0.5 s, 2 s and 10 s: VDD < 1.6 V within **≤100 ms** (scope), clean boot on release, **20/20** resets. Cell current with the magnet held ≤4 µA. With the reed open, Q3/R15 add 0 µA (T2 unchanged) |
| T5 | **Wake** | **(v4.5, B1 — rewritten, option (b)):** shake / tilt the board to fill the FIFO past the watermark (FTH 31); confirm the collar wakes on INT2 (P24), burst reads, and classifies; every watermark wake produces a FIFO burst read and a classified window; no window is lost when the collar is shaken continuously for a minute. Classification runs continuously whatever the INT1 state (log windows during "sleep"). **The sleep-duration claim is DROPPED: there is no SLEEP_DUR readback to test** (SLEEP_DUR=1 is 42.24 s at 12.5 Hz, but SLEEP_ON is 0 so the duration does nothing). The old T5 row (INT1 wake within ≤100 ms + "SLEEP_DUR reads back 1 (≈41 s)") is deleted — INT1 is no longer a wake source (fix #8) and the 40.96 s figure was wrong |
| T6 | **IP67 soak** | 1 m water, 30 min, sealed pod with a cell; no ingress (tissue/indicator inside), and it still advertises afterwards |
| T7 | **Breakaway** | Strap and buckle release at the specified force (target 25–40 kgf, record the actual) and don't release below 15 kgf in normal pull |
| T8 | **BLE range** | Pod on a collar or water-filled bottle at cow-neck height: ≥95% of payloads received at ≥30 m line of sight (1M PHY); report Coded PHY range |
| T9 | Payload check | 12 bytes decode correctly; activity byte in 4 mg steps; temperature byte tracks the trend (±15 °C offset allowed, documented) |
