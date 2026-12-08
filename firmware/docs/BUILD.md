# Build instructions — v4.5 collar firmware

## Plain statement

**The Phyplus target build was NOT possible on this VM and no binary
is delivered.** The SDK is Keil uVision + ARM Compiler 5; its libraries
are Keil-format. This VM has no Keil, and no `arm-none-eabi-gcc`
either. What is delivered instead: host-tested C (all portable sources
pass their host tests — see the firmware README) plus a host gcc
`-fsyntax-only` parse check of the target-only sources against minimal
stub SDK headers. A parse check is not a build: it cannot catch
link-time problems (missing SDK library symbols, scatter-load layout,
startup code) or any behaviour.

## Host build (gcc, make) — works here

Prerequisites: `gcc`, `make`, `python3` (numpy/pandas for the data
files; `scikit-learn` only for `check_loco.py` — see the README for
the venv route, the system python3 lacks it).

```
cd v4.5-firmware/host
make run        # builds + runs all host tests, syntax-check, LOCO check
make all        # build the test binaries only
make syntax-check   # parse hal_phy6252.c, app_main.c + portable sources
                    # against host/stubs/sdk/ (stub SDK headers)
make clean
```

Expected results (verified 3 Dec 2026, fix round v4.5-fw-1 — see the
firmware README for the numbers): `test_features` PASS,
`test_classifier` PASS (in-sample acc 0.894), `test_guard` +
`test_guard_safer` PASS (incl. guard window), `test_payload`
PASS (21-byte advert, collar ID at adv[7..8]), `test_dw12` PASS,
`test_hal` PASS (incl. P31 high-Z + UART park-down),
`test_flash_store` PASS (v4 record + v3 migration, incl.
save_checked gates), `test_shift` PASS, `test_start_delay` PASS,
`test_factory_cal` PASS (incl. `ID <n>` parse/range),
`test_rotation` PASS, `test_app_main` +
`test_app_main_safer` PASS (N1/N2, guard window, P34 latch, P31,
flash deferral/retry, ID end to end, plus v4.5-fw-1: A3 delay
sweep 0/50/104/106 ms, A4 retention mirror + 48 h low then warm
reset, A5 UART park end to end, A6 burst-abort retry, A8 adv-end
notice), `syntax-check` clean (no warnings),
`check_loco.py` PASS (LOCO on C features acc 0.803 / macro F1 0.788 /
rumination R 0.792). The suite takes ~47 s (most of it the 48 h
A4 loop in `test_app_main` ×2 variants).

Compiler flags: `-O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter`.
The code is C11, no dynamic allocation on the target path (host tests
may allocate). Keep it warning-clean: a new warning is a failed build
until explained.

## Target build (Keil uVision + ARM Compiler 5) — NOT run here

Do this on a Windows machine (or a VM) with Keil MDK installed.

1. **SDK setup.** The Phyplus SDK lives at `~/workspace/collar-fw/sdk`
   in this workspace (read-only viewing here — see the security rule in
   the task / `docs/SDK_NOTES.md`: never run, build, copy, move, or
   source any file from it on this VM, never add it to PATH or a repo).
   Copy the SDK to the build machine by whatever channel the team
   normally uses for the SDK — do NOT commit it to the collar repo.
   The SDK version in this workspace is the one the headers were
   verified against; if the build machine has a different SDK version,
   re-verify every call in `docs/SDK_NOTES.md` before trusting the
   build.
2. **Start from an SDK example project.** Use the SDK's BLE
   broadcaster example as the base (it already has the OSAL task
   table, the GAP role, the scatter file, and the startup code). Do
   NOT start from an empty Keil project — the OSAL + BLE stack bring
   their own `main()`, task table, and linker layout.
3. **Add the collar sources** to the example project (all of `src/`):
   `hal_phy6252.c`, `i2c_bb.c`, `dw12.c`, `guard.c`, `payload.c`,
   `classifier.c`, `features.c`, `tree.c`, `flash_store.c`,
   `retain_seq.c` (v4.5-fw-1, A4 — the sequence retention mirror),
   `app_main.c`. Do NOT add the `host/` files or `host/stubs/`.
4. **Include paths.** Add `src/` plus the SDK include paths the
   example already uses (`components/driver/gpio`,
   `components/driver/adc`, `components/driver/clock`,
   `components/driver/pwrmgr`, `components/driver/flash`,
   `components/ble/include`, `components/profiles/Roles`,
   `components/osal/include`, `components/inc`, ...). The collar
   sources include SDK headers by bare name (`"gpio.h"`, `"adc.h"`,
   `"broadcaster.h"`, `"gap.h"`, `"OSAL.h"`, `"OSAL_Timers.h"`,
   `"osal_snv.h"`, `"flash.h"`, `"clock.h"`, `"pwrmgr.h"`).
5. **Register the OSAL task.** In the example's OSAL task table
   (`osal_Tasks.c` or equivalent), add the collar task:
   `collar_Init` / `collar_ProcessEvent` from `src/app_main.c`, and
   give it a task ID. The collar task ID is passed to `collar_Init()`;
   `app_main.c` uses it for its timers and GPIO-IRQ events.
6. **Target settings.**
   - Device: PHY6252 (Cortex-M0). ARM Compiler 5 (the SDK libraries
     are Keil-format — do not try ARM Compiler 6 or gcc).
   - No FPU: the DSP uses fixed-point integers plus float only at the
     final feature scaling (once per 10 s window — affordable in
     software float, but confirm the code-size impact in the map file).
   - Preprocessor: `COLLAR_VARIANT_SAFER=1` for the Safer build (U6
     fitted), `0` (default) for Cheapest; `COLLAR_TAMPER_FITTED=1`
     only if the tamper loop is fitted; `COLLAR_ODR_25HZ=1` only for
     the 25 Hz build (default 12.5 Hz). Do NOT define
     `COLLAR_HOST_TEST` (that macro is host-only; `hal_phy6252.c`
     `#error`s if it is set). The flag must match the HARDWARE fitted:
     Safer = Q1 + R1 + U6 fitted, LINK1 DNP; Cheapest = LINK1 (0R 0402)
     hand-fitted, Q1/R1/U6 DNP — never fit both LINK1 and Q1 (see the
     PCB README correction 7 and `mfg/JOB_NOTE_JLCPCB.txt`). LINK1 is
     a hand-fit part: it is in `BOM_full.csv` only, NOT in the JLC BOM.
   - The SDK's `hal_flash_*` names collide with the collar's
     `hal_flash_*` wrappers in `hal_phy6252.h` — the wrappers go
     through the lower `spif_*` layer precisely to avoid this (see the
     comment in `hal_phy6252.c`). If the Keil link reports duplicate
     symbols, that layering is the first place to look.
7. **Scatter file — retention mirror (v4.5-fw-1, A4).** The
   sequence retention mirror (`src/retain_seq.c`) is placed with
   `__attribute__((section("RETAIN_SEQ"), zero_init))` under
   `__ARMCC_VERSION`. The Keil scatter file MUST mark the
   `RETAIN_SEQ` region UNINIT (no zero-init on reset) and put it
   in a SRAM bank that is retained in deep sleep (the same banks
   the OSAL task state uses) — otherwise the mirror is always
   invalid on boot. If the region is not marked UNINIT the
   firmware degrades gracefully (falls back to the +10080 jump,
   no worse than fw-4) but the mirror does nothing. There is no
   Keil project or scatter file in this repo — this step is done
   on the build machine, not here. Verify on the bench that the
   mirror survives a reset (see BENCH_TEST_PLAN T4).
8. **Expected first-build failures (honest list).** The syntax check
   cannot see: SDK library symbol availability (is `hal_adc_value_cal`
   in the linked library or only in the source tree? is
   `hal_fs_get_free_size` in the linked library? — both are declared
   in the SDK headers and used by the collar, see `docs/SDK_NOTES.md`),
   the scatter file's SNV/flash layout, the OSAL task-table
   integration, and the startup clock configuration. SNV ID 0x80 is
   VERIFIED SAFE against the SDK source (`components/ble/include/
   bcomdef.h:175-190`: every documented BLE NV range tops out at
   0x79; `osal_snv.c` has no ID range checks) — see `docs/SDK_NOTES.md`
   for the evidence; re-verify only if the SDK version changes. The
   32 kHz clock is selected by the firmware itself: `collar_Init()`
   calls `hal_clock_init_32k()`, which calls
   `hal_rtc_clock_config(CLK_32K_RCOSC)` (P16/P17 are unconnected on
   the PB-03F, so the 32 kHz crystal option would never start) — the
   remaining bring-up check is to confirm the example's startup code
   does not override the selection, and that `hal_now_ms()`'s 625 µs
   systick assumption holds (the collar's timing assumes the SDK timer
   `WaitUs()`, not a particular CPU clock). Budget a bring-up session
   for these; do not expect a first-try clean link.
8. **After a clean link:** flash per `docs/FLASHING.md`, then run
   `docs/BENCH_TEST_PLAN.md` T2 (sleep current + I2C rate + advert
   interval) before anything else — those three decide whether the
   power budget holds. Then T3 (adv-end notice fires once per
   advert — v4.5-fw-1 A8) and T4 (retention mirror survives a
   reset — v4.5-fw-1 A4).
