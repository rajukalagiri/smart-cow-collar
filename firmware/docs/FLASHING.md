# Flashing — v4.4 collar (SWD via TC2030)

**Status: UNVERIFIED on hardware.** No assembled board exists yet;
every step below is written from the v4.4 PCB README and the PB-03F /
PHY6252 documents, not from a successful flash. Treat the first flash
as a bring-up session, not a routine procedure.

## Interface

- **SWD pads J3 (TC2030 footprint)** on the v4.4 board: SWDIO on P2,
  SWCLK on P3. (The PB-03F module's SWD pins are P2/P3 per the PB-03F
  datasheet Table 6; the v4.4 README §3 assigns SWDIO P2 / SWCLK P3.)
- **UART** (log/debug): RX P10, TX P9 — 115200 8N1 assumed; the collar
  code does not use UART yet (no `printf` retargeting in this build),
  so UART is a future debug channel, not a flashing channel.
- **Power:** the board is battery-powered (ER14505, 3.6 V). Flashing
  while the battery is fitted is the normal path; do NOT apply 3.3 V
  from the programmer to the board's VDD rail unless the v4.4 README
  says the rail tolerates it — check the schematic first. If the
  programmer can power the target, keep it OFF and let the battery
  power the board.

## What you need

- A **TC2030 cable** (Tag-Connect TC2030-CTX or equivalent) matching
  the J3 footprint, or pogo pins / soldered wires to the J3 pads for
  the first boards. The TC2030 is a no-legs connector: it needs to be
  held (or clamped) in place during the flash.
- A **low-cost SWD programmer** that speaks Cortex-M0 SWD and is
  supported by Keil uVision (the build tool): a generic **CMSIS-DAP**
  adapter (e.g. a DAPLink-based probe) or a **J-Link** (EDU / EDU Mini
  is enough for this). Either works; CMSIS-DAP is the cheapest route,
  J-Link is the most trouble-free with Keil. A bare ST-Link is NOT
  recommended — Keil's support for it is limited and the PHY6252 is
  not an ST part, so the flash algorithm may not match.
- Keil uVision with the PHY6252 device support / flash algorithm from
  the Phyplus SDK (the SDK example project brings its own flash
  algorithm — use the example's, do not invent one).

## Procedure (first board)

1. Fit the battery (or confirm the board is powered and the module's
   VDD is present). LED check: the collar blinks P18 on a successful
   minute summary only after the firmware runs — do not expect a blink
   on a blank board.
2. Connect the TC2030 cable to J3: SWDIO, SWCLK, GND, and (if the
   probe needs it) the target-VDD sense line only — do not connect
   probe power to the board unless step 1's check says it is safe.
3. In Keil: select the probe (CMSIS-DAP or J-Link), select the
   PHY6252 target, load the flash algorithm from the SDK example.
4. **Erase + program** the `.axf`/`.hex` built per `docs/BUILD.md`.
   Verify after programming (Keil's "Verify" option).
5. Power-cycle the board (remove and refit the battery, or reset via
   the probe). First signs of life: the collar should start
   advertising (non-connectable, every 10 s) — check with a phone BLE
   scanner for the 0xFFFF company ID advert (21 bytes, `02 01 06 11
   FF FF FF` + 2-byte collar ID + 12-byte payload). If no advert appears within ~30 s,
   see the bring-up notes.
6. Record the outcome (programmer used, Keil version, flash time,
   any errors) in the bench log — the next board's procedure depends
   on it.

## Bring-up notes (if the first flash does not work)

- **SWD pins are shared.** P2/P3 are SWDIO/SWCLK on the module; if
  the firmware ever reconfigures them as GPIO the probe loses access.
  This firmware never touches P2/P3 — but if a future build does, the
  recovery is to hold the chip in reset during probe connect (Keil's
  "connect under reset" option) or to flash before that firmware
  runs.
- **No 32.768 kHz crystal on the module** (P16/P17 unconnected per the
  v4.4 README item 8). The collar runs on the internal RC / internal
  low-frequency clock; the BLE stack's sleep timing depends on it.
  If the first flash succeeds but advertising never appears, clock
  configuration is the first suspect (see `docs/SDK_NOTES.md`).
- **Magnet reset** (reed switch, v4.4 README §3.3): a magnet near the
  reed resets the collar and blanks INT1 for 500 ms. If the board
  seems dead after flashing, check no magnet is near it.
- **Guard / brown-out:** a cold or nearly-dead ER14505 can brown out
  during the flash write current. Use a fresh cell for the first
  flash; the guard's 3.05 V radio-off threshold does not apply while
  the programmer holds the chip.
