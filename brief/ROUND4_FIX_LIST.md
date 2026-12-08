# MUSE v4.5: fix list, round 4

Date: 4 Dec 2026
Scope: Smart Cow Collar v4.5 firmware (`v4.5-fw-1`), file `v4.5/firmware/src/app_main.c` (921 lines, read in full by the reviewer).
Source: full read of `app_main.c` by the reviewer, brought over from the Lucille's Monkland chat on Raju's word, 4 Dec 2026.
Status: IMPLEMENTED as v4.5-fw-2 on 2026-12-04 (Raju: "Yes, fix the
round-4 items"). All items fixed; see `v4.5/firmware/README.md`
FIX_LOG fw-2 for file:line evidence and tests. Each item needed a
host test before it could be marked DONE (project rule).

All items below were verified against the actual v4.5 files by Muse before writing this list (file:line citations are from `v4.5/firmware/src/app_main.c` unless stated otherwise).

## R1 — BLOCKER — Dead accelerometer reboots the collar forever

**Verdict: CONFIRMED REAL BUG.**
- The file promises "a beacon, not a brick" (lines 98–101, 614–620): if DW12 init fails, the collar still advertises and retries the init once per tick.
- But `collar_start_complete()` (line 391) starts the 8 s watchdog unconditionally, and the watchdog is fed only from `collar_fifo_drain()` (line 600), which returns immediately when `s_dw12_ok` is 0 (line 589).
- The tick that retries the accelerometer init runs every 10 s (`COLLAR_TICK_MS`, line 132) — later than the 8 s watchdog. So when init fails at boot, the watchdog resets the collar before the retry ever runs. It keeps rebooting.
- **Fix:** start the watchdog only when the accelerometer is up — in `collar_start_complete()`: `if (s_dw12_ok) { hal_watchdog_start(); s_wdt_on = 1; }` — and in `collar_tick_event()`, inside the successful DW12 retry: `hal_watchdog_start(); s_wdt_on = 1;`.
- **Test required:** NACK the accelerometer at boot, then check the collar stays up past 8 s and the tick retries the init.

## R2 — HIGH — First adverts after every boot carry made-up data

**Verdict: CONFIRMED.**
- Lines 804–808 build the initial advert with 3600 mV, 25 °C and zero activity (`m.temp_c = 25; m.vbat_mv = 3600;` with a zeroed minute summary). A healthy collar sends that for about a minute.
- A collar stuck as in R1 would send it repeatedly and look healthy to the gateway.
- **Fix (pick one):** either hold the first advert until the first real minute completes, or have the gateway discard the first minute after a boot (gateway plan change — `koratla-collar-gateway-plan/GATEWAY_PLAN.md`).
- **Test required:** boot, capture the first advert, confirm it is either absent until the first real minute or flagged as boot data the gateway can recognise.

## R3 — LOW — Stale comment contradicts the A8 fix

**Verdict: CONFIRMED.**
- Lines 85–89 still say the SDK "does not expose" an advert-end callback. Lines 33–39 in the same file say the opposite (the LL-level API `LL_EXT_AdvEventNotice` exists; the fw-3 claim was wrong).
- **Fix:** delete the stale sentence at lines 85–89.
- **Test required:** none (comment only) — verify by reading the file after the edit.

## R4 — LOW — A guard window can be reset mid-collection

**Verdict: CONFIRMED (mechanism); timing figure to confirm in the fix round.**
- The tick calls `collar_guard_window_start()` every 10 s (line 650), and that always calls `guard_window_reset()` (line 346, `src/guard.c:26`).
- A window with dropped samples can use up to 5 attempts × ~3 s = 15 s (reviewer's figure — confirm the exact attempt timing from `guard.c` in the fix round), longer than the tick, so a slow window gets reset instead of judged. Only matters if samples are being dropped.
- **Fix:** skip the reset when `s_guard_window_active` is already set (line 348).
- **Test required:** start a window, drop samples so it runs long, tick across it, confirm the window is judged, not reset.

## R5 — Smaller issues

### R5a — New collar ID is not on air until the next minute
**Verdict: CONFIRMED.** The ID success path replies `ID OK <n>` but never calls `collar_refresh_adv()` (only call sites are lines 551, 808, 895 — minute boundary, initial advert, fallback). **Fix:** call `collar_refresh_adv()` after a successful ID save, or document in the bench test T10b that the tester must wait a minute. **Test required:** set an ID, read the next advert, confirm the new ID is in it.

### R5b — README misstates the rejected-ID reply
**Verdict: CONFIRMED.** README line 646 says a rejected ID replies `ID REJECT <n>`. The code sends the fixed string `ID REJECT use ID 1..300\r\n` (line 249). **Fix:** correct the README to the actual string. **Test required:** none (doc only).

### R5c — `collar_refresh_adv()` stamps `s_last_radio_ms` once a minute
**Verdict: CONFIRMED as described, harmless.** The stamp fires inside `if (s_adv_enabled)` (lines 191–196) at the minute boundary when the payload is updated — even though no transmission happens exactly then (the controller advertises every 10 s regardless). That causes a 150 ms false drop once a minute. **Fix:** optional — move the stamp to the advert-end event, or leave it and record it as a known harmless false drop. **Test required:** if fixed, a test showing no false drop at the minute boundary.

## Correction to the earlier review (accepted)

The advert-end notice does NOT add meaningful wake-ups: the advert interval is 10 s (line 799, `COLLAR_ADV_INTERVAL_DEF_MS`), so it fires once per 10 s — negligible. The earlier wake-up concern is withdrawn.

## What looks right (no fix needed)

- P31 is returned to high-Z unconditionally.
- A pending CAL always resolves and can't hang.
- Flash saves only happen after the fresh-voltage, free-space and latch checks.
- The task statics are reset explicitly on init.
- The ID save reads the record back before replying OK.

## Mirror question — ANSWERED from the files (no upload needed)

The reviewer asked Raju to upload `retain_seq.c`, `guard.c` and `hal_phy6252.c` to check the sequence mirror and the guard window. Muse read them here instead — no upload is needed.
- The mirror lives in a NOINIT RAM section (`v4.5/firmware/src/retain_seq.h`, `retain_seq.c`): it **survives watchdog and brown-out resets** (the battery stays fitted, SRAM stays powered) but **does NOT survive a power cycle** (battery pull / reed cycle clears RAM — the magic/CRC then fail and the boot falls back to the +10080 jump, i.e. exactly the fw-4 behaviour).
- So the reviewer is **right about magnet resets** (a reed power-cycle wipes the mirror) and **wrong about brown-outs** (a brown-out is a reset, not a power removal — SRAM stays powered, so the mirror survives).
- **Still unverified:** the Keil scatter file must mark `RETAIN_SEQ` UNINIT, or the C startup code zeroes the mirror on every reset and it is always invalid (graceful degradation — falls back to the +10080 jump, no worse than fw-4, but the >7-day case is NOT fixed). No Keil project exists in the repo, so this cannot be verified from here. Add a scatter-file check to the bench/bring-up list.
- The guard window part of the reviewer's ask is R4 above (confirmed from `guard.c` / `app_main.c`).

## Not in this list (still open, unchanged)

- A1 Keil build / `.hex` / map — impossible on this VM.
- A7 company ID still `0xFFFF` — needs Raju's registration decision.
- C8 classifier targets not met on real cows (0.830 / 0.642 vs 0.85 / 0.75).
- A2 cold-start rerun — blocked; numbers from the existing fw-3 JSON (0.479 / 0.002).
