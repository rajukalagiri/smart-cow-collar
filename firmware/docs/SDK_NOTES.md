# SDK / datasheet notes — v4.4 collar firmware

Every hardware or SDK claim the firmware relies on, with the file it
was verified against — and everything that was NOT verified. "Verified"
here means **read in the SDK header/source or datasheet text on this
VM**. Nothing in this file was run on hardware. The SDK was viewed
read-only (`~/workspace/collar-fw/sdk`); no SDK file was copied into
the firmware folder, run, built, or sourced.

## Verified — Phyplus SDK (headers read)

### GPIO — `components/driver/gpio/gpio.h`
- `hal_gpio_write(uint8 gpio_pin, uint8 val)`, `hal_gpio_read(uint8
  gpio_pin)`, `hal_gpio_fast_write(uint8 gpio_pin, uint8 val)` —
  declared in gpio.h.
- `hal_gpio_pin_init(uint8 gpio_pin, GPIO_ModeTypeDef mode)` with
  `GPIO_MODE_INPUT` / `GPIO_MODE_OUTPUT`.
- `hal_gpio_pull_set(uint8 gpio_pin, GPIO_PullTypeDef type)` with
  `GPIO_FLOATING` / `GPIO_PULL_UP` / `GPIO_PULL_DOWN`.
- `hal_gpio_cfg_analog_io(uint8 gpio_pin)`.
- `hal_gpio_wakeup_set(uint8 gpio_pin, GPIO_WakeupTypeDef type)` —
  wakeup on low / high / posedge / negedge.
- `hal_gpioin_register(uint8 gpio_pin, gpioin_Hdl_t gpioin_hdl,
  gpioin_polarity_e edge)` — usage confirmed in
  `example/peripheral/gpio/Source/gpio_demo.c`.
- `hal_gpioretention_register(uint8 gpio_pin, uint8 gpio_retention)`
  / `hal_gpioretention_unregister(uint8 gpio_pin)`.
- **`gpio_pin_e` values (the pin-number trap):** GPIO_P02=2, GPIO_P03=3,
  GPIO_P07=4, GPIO_P11=7, GPIO_P14=8, GPIO_P18=12, GPIO_P23=14,
  GPIO_P24=15, GPIO_P31=19, GPIO_P32=20, GPIO_P34=22. These are NOT
  the P-numbers in `collar.h` (P11=11, P14=14, P23=23...). Passing a
  PIN_* value straight to an SDK call drives the wrong pin (11 =
  GPIO_P17, a crystal pin). All collar code translates via
  `collar_gpio_pin()` in `hal_phy6252.h`.

### ADC — `components/driver/adc/adc.h` + `adc.c` (read, never run)
- P23 = `ADC_CH1` (channel 1); 12-bit.
- Low-resolution full scale ≈ 3.45 V: `adc_Lambda[P23] = 4308639`
  (verified in adc.c for both QFN32 and TSOP16 tables), and
  `hal_adc_value_cal(ch, buf, size, high_resol, diff_mode)` computes
  the low-res path as `* adc_Lambda[ch] * 0.8 / 1000000` (mV).
- `hal_adc_init(void)`, `hal_adc_config_channel(uint8 channel,
  adc_Evt_t *evt)`, `hal_adc_start(void)`,
  `hal_adc_stop(void)`, `hal_adc_clock_config(uint8 clk)`,
  `hal_adc_init_io(uint8 pin)` — declared in adc.h.
- `hal_adc_value_read(uint8 channel)` — declared in adc.h; in
  POLLING_MODE it polls the IRQ status and fires the configured
  evt_handler synchronously (verified in `adc.c` + the SDK polling
  demo `example/peripheral/adc/source/adc_poilling_demo.c:258-261`:
  the demo sequence is `hal_adc_start(POLLING_MODE)` then
  `hal_adc_value_read(ch)`).
- **Polling-mode bug found and fixed in v4.4-fw-3 (not in any
  review):** the fw-2 code started the ADC in POLLING_MODE and
  waited for a callback — but `hal_adc_start` DISABLES the ADCC
  NVIC in that mode (`adc.c`), so the callback can never fire and
  every VBAT read would have timed out (-3) on hardware, leaving
  the guard with no voltage at all. `hal_vbat_adc_read_mv()` now
  calls `hal_adc_value_read(ADC_CH1)` after the start (the demo
  sequence). Still bench-unverified — the read must return real
  mV on hardware (T2).

### Clock — `components/driver/clock/clock.h` + `clock.c`
- `WaitUs(uint32 us)`, `WaitMs(uint32 ms)` — hardware-timer delays.
- `hal_systick()` / `hal_ms_intv()` — `hal_ms_intv` uses tick × 625 /
  1000 (read in clock.c).
- `SYS_CLK_XTAL_16M` exists as one clock option among several
  (`SYS_CLK_RC_32M`, `SYS_CLK_DBL_32M`, ...). **No module default is
  stated** — see Unverified.
- `hal_rtc_clock_config(CLK32K_e)` (`clock.h:113`); `CLK_32K_XTAL = 0`
  (32 kHz crystal on P16/P17, `clock.h:45-48`), `CLK_32K_RCOSC = 1`.
  The RCOSC branch in `clock.c:134` does not touch P16/P17. The
  collar calls it with `CLK_32K_RCOSC` at init
  (`hal_clock_init_32k()` in `hal_phy6252.c`, fix round v4.4-fw-3):
  P16/P17 are unconnected on the PB-03F, so the crystal option
  would never start. SYS_CLK_XTAL_16M is the MAIN 16 MHz crystal
  (different pins) — do not confuse it with the 32 kHz RTC crystal.
  Keil bring-up check: confirm the example's startup code does not
  override the selection (see `docs/BUILD.md` §7).

### Power manager — `components/driver/pwrmgr/pwrmgr.h` +
  `components/inc/mcu_phy_bumbee.h`
- `hal_pwrmgr_lock(uint16 mod)`, `hal_pwrmgr_unlock(uint16 mod)`,
  `hal_pwrmgr_register(uint16 mod, uint32 state)`,
  `hal_pwrmgr_RAM_retention(uint8 retention)`.
- `MOD_ADCC = 17`, `MOD_USR0 = 96`, `RET_SRAM0 = 0x01`, `RET_SRAM1 =
  0x02`, `RET_SRAM2 = 0x04` (mcu_phy_bumbee.h).

### UART — `components/driver/uart/uart.h` (read, never run)
- `hal_uart_init(uart_Cfg_t cfg, UART_INDEX_e uart_index)`,
  `hal_uart_deinit(UART_INDEX_e)`,
  `hal_uart_send_buff(UART_INDEX_e, uint8_t *buff, uint16_t len)`.
- `uart_Cfg_t`: tx_pin / rx_pin / rts_pin / cts_pin / baudrate /
  use_fifo / hw_fwctrl / use_tx_buf / parity / evt_handler
  (`uart_Hdl_t` = `void (*)(uart_Evt_t *)`).
- `uart_Evt_t`: type / data / len; `UART_EVT_TYPE_RX_DATA = 1`
  (RX data), `UART_EVT_TYPE_RX_DATA_TO = 2` (RX timeout),
  `UART_EVT_TYPE_TX_COMPLETED = 3`.
- UART0 = 0, UART1 = 1. UART RX FIFO is 16 bytes
  (`UART_RX_FIFO_SIZE`).
- The collar uses UART0 on P9 (TX) / P10 (RX), 115200 baud, for the
  factory CAL path (fix #7). **The RX-event flow (handler firing
  with RX_DATA, data/len semantics) was read, never run — confirm
  bytes arrive and the OSAL event posts on first bring-up (T10).**

### Watchdog — `components/driver/watchdog/watchdog.h` (read, never run)
- `watchdog_config(uint8 cycle)`, `hal_watchdog_feed()`.
  `WDG_4S = 1`, `WDG_8S = 2`. Polling mode is the default: on
  expiry the chip resets (no interrupt). The collar uses WDG_8S,
  fed only while FIFO windows are being completed (fix #4).

### Flash FS / SNV garbage collection — `components/osal/snv/osal_snv.c`,
  `components/libraries/fs/fs.c` (read, never run)
- `osal_snv_write()` triggers `hal_fs_garbage_collect()` inline,
  automatically, when the free space is below len + 32 — there is
  NO explicit GC call for the app to make, and the GC is a full
  multi-sector copy + sector erases that cannot be chunked to
  ≤2 ms via the SDK API. Mitigation is the save discipline itself:
  saves are rare (boot, >20 mg reference move, flag change, or
  every 256 min) and gated on the flash latch (≥3.33 V seen), so a
  GC — if it ever runs — runs on a healthy rail (fix #6).
- `hal_fs_get_free_size(uint32_t *free_size)` (`fs.h:214`) and
  `hal_fs_garbage_collect(void)` (`fs.h:280`) exist. The collar
  queries free space before every save (`flash_store_save_checked`,
  fix round v4.4-fw-3) and DEFERS the save when
  free < record_len (40) + 32, i.e. when the write would trigger
  inline GC; the caller retries on a later tick when the rail is
  healthy — a deferred record is never lost. Chunking is NOT
  implemented and is impossible through this SDK:
  `osal_snv_write()` is a single atomic call and the GC inside it
  cannot be split (`fs.c:618`: `hal_fs_item_write` fails outright
  if len > free_size).
- **SNV ID 0x80 — VERIFIED SAFE (fix round v4.4-fw-3, moved from
  the unverified list).** `components/ble/include/bcomdef.h:175-190`
  (BLE_NV_IDS): IRK 0x02, CSRK 0x03, SIGNCOUNTER 0x04, GAP Bond
  0x20–0x5f, GATT config 0x70–0x79. **0x80 is above every
  documented BLE stack NV range; no customer range is documented
  in this SDK; `osal_snv.c` has no ID range checks.** The only
  other SNV users found in the SDK (`gapbondmgr.c`, `central.c` —
  central.c's calls are commented out) use those same ranges.
  Re-verify only if the SDK version changes.

### GPIO pin_init after OUTPUT — `components/driver/gpio/gpio.c:238`
  (read, never run)
- `hal_gpio_pin_init(pin, GPIO_INPUT)` returns
  `PPlus_ERR_INVALID_STATE` when the pin is already assigned
  OUTPUT, and does NOT change DDR. The old bit-bang release()
  (pin_init INPUT after OUTPUT) therefore silently FAILED on real
  hardware: SCL/SDA stayed driven LOW after the first low and the
  bus wedged. The fast path (`hal_gpio_fast.c`, direct DDR/DR
  writes) is the fix, not just a speedup (fix #8).
- `hal_gpio_fast_write()` touches only `AP_GPIO->swporta_dr`
  (gpio.c:168-183); the sleep handler only touches wakeup /
  retention config, not DDR.
- The same refusal applies to ANY OUTPUT→INPUT switch by
  `pin_init`: fix round v4.4-fw-3 moves the P31 VBAT-enable
  direction switches AND the P9/P10 UART park-down to direct DDR
  writes (`src/hal_gpio_fast.c`) for the same reason.

### BLE GAP broadcaster — `components/ble/include/gap.h`,
  `components/profiles/Roles/broadcaster.h` + `broadcaster.c`
- `GAPRole_Init(uint8 task_id)`, `GAPRole_StartDevice(gapRolesCBs_t
  *pAppCallbacks)`, `GAPRole_SetParameter(uint16 param, uint8 len,
  void *pValue)`, `GAPRole_GetParameter`, `GAPRole_ProcessEvent`.
- `GAPROLE_ADVERT_ENABLED = 0x302`, `GAPROLE_ADVERT_OFF_TIME = 0x303`,
  `GAPROLE_ADVERT_DATA = 0x304`, `GAPROLE_SCAN_RSP_DATA = 0x305`,
  `GAPROLE_ADV_EVENT_TYPE = 0x306`.
- `GAP_ADTYPE_ADV_NONCONN_IND = 0x03` (gap.h).
- `B_MAX_ADV_LEN = 31` (bcomdef.h).
- broadcaster.c defaults `gapRole_AdvEventType =
  GAP_ADTYPE_ADV_NONCONN_IND` and checks `pGapRoles_AppCGs &&
  pfnStateChange` before calling — NULL callbacks are safe by code
  reading (not run).
- **CORRECTED in v4.5-fw-1 (A8): the controller advert-end callback
  DOES exist — at the LINK LAYER, not in the GAP role.** The fw-3
  line "No controller advert-end callback exists" was wrong: only
  the GAP-role callback table (`gapRolesCBs_t`) has none
  (`pfnStateChange` / `pfnRssiRead`). The LL API has
  `LL_EXT_AdvEventNotice(uint8 taskID, uint16 taskEvent)`
  (`components/ble/controller/ll.h:2160-2178` — "enable or disable a
  notification to the specified task using the specified task event
  whenever a Adv event ends. A non-zero taskEvent value is taken to
  be 'enable', while a zero valued taskEvent is taken to be
  'disable.'"; returns LL_STATUS_SUCCESS /
  LL_STATUS_ERROR_BAD_PARAMETER; HCI wrapper
  `HCI_EXT_AdvEventNoticeCmd` in the same file). v4.5-fw-1 wires it
  up: `hal_adv_end_notice_enable()` (`src/hal_phy6252.c:376`)
  posts `COLLAR_EVT_ADV_END` 0x0200 and the app stamps
  `s_last_radio_ms` on the real advert end, so a guard sub-sample
  within 150 ms of the REAL advert end is dropped as `tx_recent`.
  **Caveat:** the header alone does not prove the notification fires
  for LEGACY advertising — bench T3 must confirm it fires once per
  advert. The guard window (three VBAT sub-samples 3 s apart, judged
  by median) remains the primary mechanism; the notice is an
  accuracy improvement, not a dependency.
- `GAPRole_GetParameter(GAPROLE_BD_ADDR, ...)` reads the 6-byte
  device address (`broadcaster.h:55,155`); the random start delay
  hashes it (fix #5). `osal_rand()` is declared in OSAL.h:246 but
  its implementation is in a precompiled lib (seed unverified) —
  the MAC-hash delay is the verifiable route.
- `GAP_SetParamValue(uint16 param, uint16 value)` with
  `TGAP_GEN_DISC_ADV_INT_MIN = 8`, `TGAP_GEN_DISC_ADV_INT_MAX = 9`,
  `TGAP_LIM_DISC_ADV_INT_MIN = 6`, `TGAP_LIM_DISC_ADV_INT_MAX = 7`
  (gap.h). The advert interval is in units of 0.625 ms; 10 s =
  16000 units (uint16 max 16384 = 10.24 s, so 10 s fits).

### OSAL — `components/osal/include/OSAL.h`,
  `components/osal/include/OSAL_Timers.h`, `components/inc/comdef.h`
- `osal_set_event(uint8 task_id, uint16 event_flag)`,
  `osal_msg_receive(uint8 task_id)`, `osal_msg_deallocate(uint8
  *msg_ptr)`, `osal_start_timerEx(uint8 task_id, uint16 event_id,
  uint32 timeout_value)`, `osal_stop_timerEx(uint8 task_id, uint16
  event_id)`, `osal_start_reload_timer(uint8 task_id, uint16
  event_id, uint32 timeout_value)`.
- `SYS_EVENT_MSG = 0x8000` (comdef.h).

### SNV / flash — `components/osal/include/osal_snv.h`,
  `components/driver/flash/flash.h`
- `osal_snv_init(void)`, `osal_snv_read(osalSnvId_t id, uint16 len,
  void *pBuf)`, `osal_snv_write(osalSnvId_t id, uint16 len, void
  *pBuf)`, `osal_snv_compact(uint8 threshold)`. `osalSnvId_t` is
  `uint8` unless `OSAL_SNV_UINT16_ID` is defined.
- `spif_read(uint32 addr, uint8 *pBuf, uint16 len)`,
  `spif_write(uint32 addr, uint8 *pBuf, uint16 len)`,
  `spif_erase_sector(uint32 addr)`; `hal_flash_read/write/erase_sector`
  exist with the same signatures. `FLASH_BASE_ADDR = 0x11000000`.
- The collar's `hal_flash_*` wrappers called the lower `spif_*` layer
  because the wrapper names collide with the SDK's `hal_flash_*`.
  **The wrappers are DELETED in fix #9 (duplicate symbols, L6200E);
  flash_store uses SNV only.**

## Verified — LIS2DW12 (datasheet DS11811 Rev 8, in
  `v4.4-pcb/research/LIS2DW12-datasheet.pdf`)

- I2C address 0x18 (SA0 = GND); WHO_AM_I 0x0F = 0x44.
- CTRL1 0x20 = 0x20 (ODR 0010 = 12.5 Hz, Low-Power, LP1); CTRL2 0x21,
  SOFT_RESET bit 6 (0x40), IF_ADD_INC bit 2 (default 1); CTRL4 0x23 =
  0x20 (INT1_WU bit 5); CTRL5 0x24 = 0x02 (INT2_FTH bit 1); CTRL6 0x25
  = 0x00 (±2 g, LOW_NOISE 0); FIFO_CTRL 0x2E = 0xDF (Continuous 110,
  FTH 31); FIFO_SAMPLES 0x2F (Diff[5:0]); WAKE_UP_THS 0x34 = 0x02
  (62.5 mg); WAKE_UP_DUR 0x35 = 0x01 (SLEEP_DUR 1 → (16+512)/12.5 =
  42.24 s — DS11811 Rev 8 Table 71: default 0000 = 16/ODR, 1 LSB =
  512/ODR, so SLEEP_DUR=n is (16+512n)/ODR; the old "40.96 s"
  omitted the 16/ODR base. With SLEEP_ON=0 the duration does
  nothing — v4.5-fw-1, B1); WAKE_UP_SRC 0x38; ALL_INT_SRC 0x3B; CTRL7 0x3F = 0x20
  (INTERRUPTS_ENABLE bit 5).
- OUT_X_L 0x28 … OUT_Z_H 0x2D; reading 0x28–0x2D returns the OLDEST
  FIFO sample in non-Bypass modes (datasheet §6.4).
- **OUT_T 0x26 is 8-bit, 1 °C/LSB, 0 LSB = 25 °C** (datasheet §8.10,
  verified in the text). The v4.4 README §3.4 phrase "12-bit, 16
  LSB/°C" refers to the OUT_T_L 0x0D / OUT_T_H 0x0E register pair —
  a different register pair. The driver uses 0x26 per the task spec.
  **B8 decision (v4.5-fw-1): 0x26 is the one temperature source.**
  The spec §2.3 is amended to 0x26; the 0Dh/0Eh pair is not used.
  Reasons: 0x26 is the implemented and host-tested behaviour
  (`host/test_dw12.c`: 0x05 → 30 °C, 0xFF → 24 °C;
  `dw12_read_temp_c` = 25 + int8), datasheet §8.10 documents OUT_T
  as THE temperature output, and the payload byte is int8 °C
  trend-only (±15 °C offset), so 1 °C/LSB is ample.
- SLEEP_DUR: DS11811 Rev 8 Table 71 — default 0000 = 16/ODR, 1 LSB =
  512/ODR, so SLEEP_DUR=n is (16+512n)/ODR; SLEEP_DUR=1 at 12.5 Hz =
  42.24 s (v4.5-fw-1, B1 — the old "40.96 s" omitted the 16/ODR
  base). With SLEEP_ON=0 the duration does nothing and there is no
  sleep-duration readback to test; the driver never relies on the
  exact sleep-dur value.

## NOT verified — do not trust until the bench session

1. **PHY6252 CPU clock on the PB-03F.** The PB-03F datasheet text
   searched does not state the CPU clock; `SYS_CLK_XTAL_16M` is one
   option among several in clock.h with no stated module default.
   Consequence: no cycle-counted delay loop anywhere in the collar
   code — timing uses `WaitUs()` (hardware timer) and the I2C rate
   is a named constant `I2C_BB_HALF_US` (default 1 µs) with a
   calibration TODO. Measure the real I2C rate on the bench (T2).
2. **`hal_now_ms()` tick = 625 µs.** Read from `hal_ms_intv` in
   clock.c, not from a datasheet statement. Bench-check against a
   stopwatch (affects the 45 ms guard settle and the 500 ms INT1
   blank, both of which are long enough that a small error is
   harmless — but verify).
3. **ADC read end to end.** The flow was re-read from `adc.c` in
   fix round v4.4-fw-3 and a real bug found and fixed in code (the
   fw-2 code waited for a callback that POLLING_MODE never fires;
   `hal_vbat_adc_read_mv()` now calls `hal_adc_value_read()` after
   the start, the SDK demo sequence). Still never run: if the read
   returns no value on hardware, the guard has no VBAT and the
   collar must fall back to a safe state (the app treats a failed
   ADC read as "do not change guard state"). Bench-verify the read
   returns real mV (T2).
4. **Which TGAP advert-interval pair the broadcaster path uses**
   (GEN vs LIM discoverable). `hal_adv_set_interval_ms` sets both
   pairs; bench-measure the real interval (T2/T8).
5. **LED polarity on P18 — VERIFIED ACTIVE-LOW (netlist, fix #2).**
   D1 anode is on /VDD, cathode → R4 → P18 (v4.3 netlist, nets
   /LED_R_K and /VDD). "Off" = P18 HIGH (or high-Z), retained in
   sleep. Bench-check the current between blinks (T11).
6. **`hal_gap_start` / GAP role start with NULL callbacks, and
   `hal_pwrmgr_RAM_retention` behaviour.** Signatures verified;
   behaviour on hardware not run.
7. **Raw-flash wrappers.** `hal_flash_*` (via `spif_*`) were
   DELETED in fix #9 (duplicate SDK symbols) and are unused by
   `flash_store` (SNV is used). Do not re-add them without
   reserving a linker region and renaming them to `collar_flash_*`.
8. **Target build.** No Keil / ARM toolchain on this VM; no binary.
   Host gcc `-fsyntax-only` against stub SDK headers passes — a
   parse check, not a build.
9. **SDK `i2c_io.c` is BROKEN (verified by reading).** Its pins are
    `#define`d to `GPIO_DUMMY`, the `SDA_H`/`SDA_L` macros drive SCL,
    and header/source names mismatch. The collar never uses it; the
    bit-bang driver in `i2c_bb.c` is written from scratch. If a
    future SDK version fixes it, re-verify before switching — the
    bit-bang driver is the tested path.
10. **No 32.768 kHz crystal on the PB-03F** (P16/P17 unconnected per
    the v4.4 README). Fix round v4.4-fw-3 selects the internal
    RCOSC at init (`hal_clock_init_32k()`); the BLE stack's sleep
    timing runs on the internal low-frequency clock. If advertising
    never appears after a successful flash, check the RCOSC
    selection took effect — clock configuration is the first
    suspect.
