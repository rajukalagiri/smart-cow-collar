/* app_main.c — OSAL task wiring the v4.5 collar together.
 *
 * This file contains NO SDK calls: everything goes through hal_phy6252.h
 * (the only file that calls the SDK is hal_phy6252.c). Integration with
 * the SDK example project is described in docs/BUILD.md: the Keil
 * project registers collar_Init() / collar_ProcessEvent() in its OSAL
 * task table (osal_Tasks.c) and calls osal_start_system().
 *
 * EVENT FLOW
 *   Power-on / reed reset
 *     -> collar_Init(): RAM retention, GPIO setup (LED init, unused
 *        pins pulled down), I2C + DW12 init (soft-reset first, then
 *        one dw12_clear_ints()), load flash_store, seed guard +
 *        classifier, GAP broadcaster configured with the initial
 *        advert payload built but advertising OFF, then a random
 *        0-10 s start delay (fix #5).
 *     -> COLLAR_EVT_START (after the delay): one guard sample is
 *        taken FIRST; only after it is judged does the start
 *        complete — advertising on, 10 s tick started, watchdog
 *        enabled (fix #4/#5).
 *   INT2 (P24, FIFO watermark, rising) -> COLLAR_EVT_FIFO
 *     -> burst-read up to 31 samples -> classifier_feed_fifo() ->
 *        on every 10 s window: features + tree (NEVER gated on INT1).
 *        On every 6th window (one minute): read OUT_T, build the
 *        12-byte payload, bump the sequence, refresh the advert, blink
 *        the LED (<= 2 ms), persist the store if the guard allows.
 *        A successful drain feeds the watchdog (fix #4).
 *   10 s tick -> COLLAR_EVT_TICK
 *     -> guard WINDOW (fix round v4.4-fw-3, audit #3): three VBAT
 *        sub-samples spaced 3 s apart (COLLAR_EVT_GUARD_NEXT), judged
 *        by their MEDIAN — no single sample, and no dependence on
 *        catching one sample at a precise instant after a TX. The
 *        150 ms drop keys on the last radio touch, stamped in
 *        collar_refresh_adv() while advertising is on and (fix
 *        round v4.5-fw-1, A8) on COLLAR_EVT_ADV_END, posted by the
 *        controller at the real end of every advert
 *        (LL_EXT_AdvEventNotice — the fw-3 claim that no such
 *        callback exists was wrong; the LL-level API exists, only
 *        the GAP-role callback table has none). DW12 retry
 *        if init failed, tamper read (if fitted), FIFO stall drain.
 *        The P34 supervisor check is NOT polled here anymore (a short
 *        SUP_OUT pulse between polls would be missed): P34 is a
 *        falling-edge interrupt (COLLAR_EVT_SUP_OUT, Safer only)
 *        that latches the sticky guard flag.
 *   INT1 (P7): REMOVED as a wake source and IRQ (review B3/a5, fix
 *     #8). The DW12's INT1 pin still toggles (CTRL4 INT1_WU is set)
 *     but nothing listens: P7 is an input with no wake and no IRQ,
 *     and liveness is proven by the advancing sequence + activity
 *     byte in the payload, not by a motion interrupt. The old
 *     COLLAR_EVT_INT1 handler (deliberately ignored) and the 500 ms
 *     INT1 blank are deleted with it.
 *   Factory cal (UART0, fix #7): for the first 60 s after boot the
 *     collar listens on UART0 (P9 TX / P10 RX, 115200 baud) for
 *     CAL / VER / ?. CAL triggers a guard sample and sets the VBAT
 *     calibration offset from the 3.30 V bench supply; VER reports
 *     the version + collar ID + offset. `ID <n>` (fix round
 *     v4.4-fw-4) sets the collar ID in flash and confirms by
 *     reading it back. After 60 s the UART is de-inited (zero
 *     field power cost) and P9/P10 are parked with pull-downs
 *     (fix round v4.4-fw-3, N4). See factory_cal.h for the command set.
 *
 * POWER DISCIPLINE
 *   - No pwrmgr lock is held in steady state: the OSAL power manager
 *     deep-sleeps the PHY6252 between events. Locks are taken only
 *     around the ADC read and released immediately.
 *   - Guard settle: P31 driven LOW, held LOW in GPIO retention, then
 *     the task SLEEPS for 45 ms (GUARD_SETTLE timer event) — never a
 *     busy-wait (a busy-wait would cost +13.5 uA; sleeping costs ~0.1 uA).
 *   - FIFO reads are single bursts at the bit-bang rate (target
 *     >= 400 kHz effective); the MCU is awake only for the burst.
 *   - LED: one blink per minute, <= 2 ms on P18.
 *   - Flash (SNV) writes: only when the pre-write gates pass
 *     (fix round v4.4-fw-3, audit #2: free FS space >= record+32
 *     so the write cannot trigger inline GC, AND a FRESH VBAT
 *     sample >= 3330 mV taken immediately before the write, AND
 *     the guard flash latch). A deferred save is retried on a
 *     later guard window — never dropped. At most one save attempt
 *     per minute, one short record.
 *   - TX-recency proxy: the controller transmits on its own schedule,
 *     so the app cannot know the exact TX instant. s_last_radio_ms is
 *     stamped ONLY when advertising is actually on (fix round
 *     v4.4-fw-3, N1: collar_refresh_adv() used to stamp it in Init
 *     while advertising was OFF, which dropped the first guard
 *     sample on ~1% of boots); a guard sub-sample within 150 ms of
 *     that stamp is dropped from the window (fix #7 / B7: the
 *     review's exact +100 ms post-TX sampling is keyed on the
 *     controller adv-end notice, which the SDK DOES expose at LL
 *     level (LL_EXT_AdvEventNotice) and which v4.5-fw-1 wired up
 *     (A8) — the median-of-3 window is the mitigation when the
 *     notice is unavailable, and the 2-consecutive-window rule is
 *     the real protection).
 *     Residual risk (a sample landing just after a controller TX) is
 *     small — sub-samples are spaced 3 s apart against a 10 s
 *     advert period, so at most one of three can be post-TX — and
 *     is documented in guard.h. In the Safer build the TPS3839
 *     supervisor is the primary brown-out detector (it sees the
 *     real in-pulse dip); the ADC median is slow confirmation.
 *
 * FAILURE BEHAVIOUR
 *   - DW12 init fails (NACK / WHO_AM_I mismatch): the collar still
 *     advertises (last payload, sequence advancing) and retries the
 *     init once per tick until it succeeds. A collar with no accel is
 *     a beacon, not a brick.
 *   - FIFO stall: INT2 is rising-edge-only, so a level that stays
 *     high (or a missed edge) stalls the stream. The tick drains
 *     the FIFO if it holds a full watermark or no FIFO event has
 *     arrived for > 5 s. If the stall lasts > 8 s the watchdog
 *     resets the collar — that is the backstop, not a bug (fix #4).
 *   - Guard RADIO_OFF: adverts stop (hal_adv_enable(0)), the tick
 *     becomes a 60 s re-check, everything else keeps running.
 */
#include "hal_phy6252.h"
#include "hal_gpio_fast.h"
#include "collar_events.h"
#include "retain_seq.h"
#include "i2c_bb.h"
#include "dw12.h"
#include "guard.h"
#include "classifier.h"
#include "payload.h"
#include "flash_store.h"
#include "start_delay.h"
#include "factory_cal.h"
#include <string.h>
#include <stdio.h>

/* OSAL event bits for this task: see src/collar_events.h (split out
 * in fix round v4.4-fw-3 so the host harness can drive them).
 * 0x0010 was COLLAR_EVT_INT1, deleted with the INT1 wake/IRQ removal
 * (fix #8) — nothing in this task uses it anymore, and this task's
 * event table IS collar_ProcessEvent() below, so the bit is REUSED
 * for COLLAR_EVT_CAL_RX (fix #7). */

#define COLLAR_TICK_MS           COLLAR_ADV_INTERVAL_DEF_MS  /* 10 s */
#define COLLAR_LED_ON_MS         2
/* Factory-cal UART window (fix #7): 60 s from boot, then de-init. */
#define COLLAR_CAL_WINDOW_MS     60000u
/* Factory-cal line buffer (a CAL line is 4 bytes; 32 is ample). */
#define COLLAR_CAL_LINE_LEN      32
/* FIFO stall threshold (fix #4): drain in the tick if no FIFO
 * event has arrived for longer than this. */
#define COLLAR_FIFO_STALL_MS     5000u

static uint8_t s_task_id = 0;
static uint8_t s_dw12_ok = 0;
static uint8_t s_guard_sampling = 0;  /* P31 LOW, settle pending */
static uint32_t s_last_radio_ms = 0;  /* last app touch of the radio */
static uint8_t s_radio_touched = 0;   /* set on the first real stamp (N1):
                                       * without this, the initial 0
                                       * value would look "recent" for
                                       * the first 150 ms after boot
                                       * and drop the first guard
                                       * sample anyway */
static uint8_t s_adv_enabled = 0;     /* advertising actually on (N1) */
static uint32_t s_last_tick_ms = 0;
static uint32_t s_last_fifo_ms = 0;   /* last successful FIFO drain */
static uint8_t s_wdt_on = 0;          /* watchdog enabled (fix #4) */
static uint8_t s_start_pending = 0;   /* start sample in flight (fix #5) */
static uint8_t s_cal_uart_on = 0;     /* factory UART up (fix #7) */
static uint8_t s_cal_pending = 0;     /* CAL measurement in flight */
static char s_cal_line[COLLAR_CAL_LINE_LEN];
static uint8_t s_cal_len = 0;
/* Guard window (fix round v4.4-fw-3, audit #3): 1 = a window is
 * being collected, 0 = idle. s_win_attempts counts sub-samples
 * finished in this window (including tx_recent drops); after 5
 * attempts the window is judged with whatever it collected, so a
 * run of dropped samples cannot stall the guard forever. */
static uint8_t s_guard_window_active = 0;
static uint8_t s_win_attempts = 0;
/* Flash save pending (fix round v4.4-fw-3, audit #2): minute_done
 * sets this when a save is due; the save attempt runs in the next
 * guard-window judge, using that window's last sub-sample as the
 * FRESH VBAT sample (read milliseconds before the write). Cleared
 * only on a successful save; a defer leaves it set so the next
 * window retries. */
static uint8_t s_flash_save_pending = 0;

/* Forward: the CAL handler (below) triggers a guard sample, whose
 * function is defined further down. */
static uint8_t collar_guard_sample_start(void);
static collar_store_t s_store;
static uint8_t s_adv[PAYLOAD_ADV_DATA_LEN];
static uint8_t s_have_adv = 0;
static uint8_t s_tamper_open = 0;
/* Last minute summary put on air (fix round v4.5-fw-2, R5a): kept
 * so the factory `ID` handler can rebuild the advert with the new
 * ID immediately instead of waiting for the next minute boundary.
 * Set by collar_refresh_adv() on every build (placeholder at Init,
 * real minute at each minute boundary). */
static minute_summary_t s_last_minute;

static void collar_refresh_adv(const minute_summary_t *m)
{
    minute_summary_t mm = *m;
    mm.sequence = s_store.sequence;
    s_last_minute = *m;  /* R5a: remember what is on air */
    /* Collar ID (fw-4): broadcast in every advert from flash. */
    payload_build_adv(&mm, s_store.collar_id, s_adv);
    (void)hal_adv_set_payload(s_adv, sizeof(s_adv));
    /* N1 (fix round v4.4-fw-3): stamp the radio touch ONLY when
     * advertising is actually on. collar_Init builds the initial
     * advert while advertising is OFF — stamping there made the
     * first guard sample land inside the 150 ms ignore window on
     * 0-~105 ms start delays (~1% of boots) and dropped it.
     * NOTE (fix round v4.5-fw-2, R5c — DECISION, stamp KEPT): this
     * stamp fires at the minute boundary when the payload is
     * updated, even though no transmission happens exactly then
     * (the controller advertises every 10 s on its own schedule),
     * so it can cause one harmless 150 ms false drop per minute.
     * Moving the stamp to the advert-end event alone was
     * considered and rejected: the ADV_END notice (A8) is the
     * accurate stamp, but this stamp is its fallback if the
     * notice is ever disabled or does not arrive, and losing
     * tx_recency entirely is worse than an occasional dropped
     * sub-sample — the 5-attempt window absorbs it. Recorded as
     * a known harmless false drop; see README FIX_LOG fw-2. */
    if (s_adv_enabled) {
        s_last_radio_ms = hal_now_ms();
        s_radio_touched = 1;
    }
    s_have_adv = 1;
}

static void collar_led_blink(void)
{
    hal_led_on();
    (void)hal_timer_start(s_task_id, COLLAR_EVT_LED_OFF, COLLAR_LED_ON_MS);
}

/* ---- Factory calibration (fix #7) ---- */
static void collar_cal_reply(const char *s)
{
    if (!s_cal_uart_on || s == NULL) return;
    (void)hal_factory_uart_send((const uint8_t *)s,
                                (uint16_t)strlen(s));
}

static void collar_cal_handle_line(const char *line)
{
    char buf[64];
    switch (factory_cal_parse(line)) {
    case FACTORY_CAL_NONE:
        break;  /* blank line — no reply */
    case FACTORY_CAL_CAL:
        if (s_cal_pending) {
            collar_cal_reply("CAL BUSY\r\n");
        } else {
            s_cal_pending = 1;
            (void)collar_guard_sample_start();
            /* The reply comes from collar_guard_sample_finish()
             * when the sample lands. If a sample is already in
             * flight, ITS finish resolves the CAL. */
        }
        break;
    case FACTORY_CAL_SET_ID: {
        /* Collar ID (fw-4): set in flash and confirmed by reading it
         * back. The save bypasses the guard gate, exactly like the
         * CAL save below: the bench supply holds the rail at a known
         * 3.30 V, so the write cannot brown the cell out (one short
         * SNV record). The whole record is saved — harmless, and it
         * keeps the should_save snapshot consistent. The read-back
         * loads the record into a scratch store and compares the ID,
         * which proves the value is actually in flash, not just in
         * RAM; note_saved() is called again afterwards so the
         * load's minute-0 snapshot does not restart the 256-minute
         * periodic-save clock. */
        uint16_t id;
        collar_store_t back;
        if (!factory_cal_id_arg(line, &id)) {
            collar_cal_reply("ID REJECT use ID 1..300\r\n");
            break;
        }
        s_store.collar_id = id;
        if (flash_store_save(&s_store) == 0) {
            flash_store_note_saved(&s_store, hal_now_ms() / 60000u);
            if (flash_store_load(&back) == 0
                && back.collar_id == id) {
                flash_store_note_saved(&s_store,
                                       hal_now_ms() / 60000u);
                /* (Fix round v4.5-fw-2, R5a: rebuild the advert
                 * NOW with the new ID — the old code left the
                 * previous ID on air until the next minute
                 * boundary. The sequence is unchanged (same
                 * minute), so the gateway dedups it as the same
                 * record; in the normal factory flow the ID is
                 * set before the first minute completes, so this
                 * re-advertises the placeholder minute, which the
                 * gateway discards per the R2 rule.) */
                collar_refresh_adv(&s_last_minute);
                (void)snprintf(buf, sizeof(buf), "ID OK %u\r\n",
                               (unsigned)id);
            } else {
                (void)snprintf(buf, sizeof(buf),
                               "ID FAIL readback mismatch\r\n");
            }
        } else {
            (void)snprintf(buf, sizeof(buf), "ID FAIL save error\r\n");
        }
        collar_cal_reply(buf);
        break;
    }
    case FACTORY_CAL_VER:
        (void)snprintf(buf, sizeof(buf), "%s id=%u offset=%+ld mV\r\n",
                       COLLAR_FW_VERSION,
                       (unsigned)s_store.collar_id,
                       (long)s_store.vbat_cal_offset_mv);
        collar_cal_reply(buf);
        break;
    case FACTORY_CAL_HELP:
        (void)snprintf(buf, sizeof(buf), "%s id=%u offset=%+ld mV\r\n",
                       COLLAR_FW_VERSION,
                       (unsigned)s_store.collar_id,
                       (long)s_store.vbat_cal_offset_mv);
        collar_cal_reply(buf);
        collar_cal_reply("Commands: CAL VER ID <1..300> ?\r\n");
        break;
    case FACTORY_CAL_UNKNOWN:
    default:
        collar_cal_reply("ERR unknown command. Commands: CAL VER ID <1..300> ?\r\n");
        break;
    }
}

/* Drain the factory-UART ring into the line buffer; a line (LF or
 * CR) is parsed when complete. Runs on COLLAR_EVT_CAL_RX. */
static void collar_cal_rx_event(void)
{
    uint8_t chunk[16];
    uint16_t n = hal_factory_uart_read(chunk, sizeof(chunk));
    uint16_t i;
    for (i = 0; i < n; i++) {
        char c = (char)chunk[i];
        if (c == '\n' || c == '\r') {
            if (s_cal_len > 0) {
                s_cal_line[s_cal_len] = '\0';
                collar_cal_handle_line(s_cal_line);
                s_cal_len = 0;
            }
        } else if (s_cal_len < sizeof(s_cal_line) - 1) {
            s_cal_line[s_cal_len++] = c;
        } else {
            /* Line too long: drop it and say so once. */
            s_cal_len = 0;
            collar_cal_reply("ERR line too long\r\n");
        }
    }
}

/* One guard sub-sample: P31 LOW (retained) -> sleep 45 ms -> settle
 * event reads P23 -> P31 high-Z. Called from the tick, the start
 * event, the guard-next event, and the CAL path; the read happens
 * in the settle event handler below. Returns 1 if a sample was
 * started, 0 if one is already in flight or the RADIO_OFF re-check
 * is not due yet. */
static uint8_t collar_guard_sample_start(void)
{
    uint32_t now = hal_now_ms();
    if (s_guard_sampling) return 0;  /* a sample is already in flight */
    if (guard_state() == GUARD_RADIO_OFF
            && (uint32_t)(now - guard_next_recheck_ms()) >= 0x80000000u
            && guard_next_recheck_ms() != 0)
        return 0;  /* too early for the 60 s re-check */
    hal_vbat_en_low();
    (void)hal_gpio_retention_register(PIN_VBAT_EN);
    s_guard_sampling = 1;
    (void)hal_timer_start(s_task_id, COLLAR_EVT_GUARD_SETTLE,
                          GUARD_SETTLE_MS);
    return 1;
}

/* Start a guard WINDOW (fix round v4.4-fw-3, audit #3): reset the
 * median collector and take the first sub-sample. The window
 * completes in collar_guard_sample_finish() after
 * GUARD_WINDOW_SAMPLES sub-samples (or 5 attempts).
 * (Fix round v4.5-fw-2, R4: if a window is already running, do
 * NOTHING — do not reset it. A window with dropped samples runs
 * up to 5 attempts x 3 s = ~12 s, longer than the 10 s tick, so
 * the old unconditional reset discarded slow windows instead of
 * judging them. A lost GUARD_NEXT timer cannot stall the guard
 * here: the next event is armed by hal_timer_start in the finish
 * handler, and a dead task is caught by the watchdog (which runs
 * whenever the accelerometer is up, R1).) */
static void collar_guard_window_start(void)
{
    if (s_guard_window_active) return;  /* window already running */
    guard_window_reset();
    s_win_attempts = 0;
    s_guard_window_active = 1;
    if (!collar_guard_sample_start()) s_guard_window_active = 0;
}

/* Flash save attempt (fix round v4.4-fw-3, audit #2). Runs in the
 * guard-window judge, so `fresh_mv` is the window's last
 * sub-sample, read milliseconds before this write — NOT the
 * latched guard reading. `now_minutes` is minutes since boot.
 * On success: note_saved() + clear the pending flag. On a defer
 * (-4/-5/-6): leave the pending flag set — the next window retries
 * — and leave should_save() true (no note_saved). Returns the
 * save_checked() code (0 = saved). */
static int collar_flash_save_attempt(int32_t fresh_mv,
                                     uint32_t now_minutes)
{
    uint32_t free_size = 0;
    int rc;
    if (!flash_store_should_save(&s_store, now_minutes)) {
        s_flash_save_pending = 0;
        return 0;
    }
    if (!guard_flash_allowed()) return -6;  /* latch clear: defer */
    if (hal_fs_free_size(&free_size) != 0) return -4;  /* unknown: defer */
    rc = flash_store_save_checked(&s_store, free_size, fresh_mv,
                                  guard_flash_allowed());
    if (rc == 0) {
        flash_store_note_saved(&s_store, now_minutes);
        s_flash_save_pending = 0;
    }
    return rc;
}

/* Start completion (fix #5): runs once, after the first guard
 * sample has been judged. Advertising is already enabled by the
 * guard finish above (per the guard state); here the tick and the
 * watchdog start. The watchdog is enabled HERE, not in
 * collar_Init: an 8 s watchdog enabled at boot would fire during
 * a 0-10 s start delay. NOTE (N1): no s_last_radio_ms stamp here —
 * the stamp lives in collar_refresh_adv() and only fires while
 * advertising is on.
 * NOTE (fix round v4.5-fw-2, R1): the watchdog starts ONLY when
 * the accelerometer is up. It is fed only from collar_fifo_drain(),
 * which returns immediately while s_dw12_ok is 0 — so starting it
 * with a dead accelerometer would reset the collar before the
 * 10 s tick retry ever runs (endless reboot, breaking the
 * "beacon, not a brick" promise). With the accelerometer down
 * the collar stays up as a beacon and the tick retries the init;
 * the watchdog starts in collar_tick_event() when the retry
 * succeeds. */
static void collar_start_complete(void)
{
    (void)hal_timer_start(s_task_id, COLLAR_EVT_TICK, COLLAR_TICK_MS);
    if (s_dw12_ok) {
        hal_watchdog_start();
        s_wdt_on = 1;
    }
}

/* Start event (fix #5): after the random delay, take one guard
 * WINDOW first (fix round v4.4-fw-3: the start sample is a window,
 * like every other guard judgement). The start completes in
 * collar_guard_sample_finish() when s_start_pending is set. If no
 * sample can start (one already in flight — cannot happen at boot,
 * but never deadlock the start), complete it without a fresh sample. */
static void collar_start_event(void)
{
    s_start_pending = 1;
    collar_guard_window_start();
    if (!s_guard_window_active) {
        s_start_pending = 0;
        collar_start_complete();
    }
}

/* Next guard sub-sample (fix round v4.4-fw-3, audit #3): 3 s after
 * the previous sub-sample finished, take the next one. If the
 * window already completed (or was never started), this is a no-op. */
static void collar_guard_next_event(void)
{
    if (!s_guard_window_active || s_guard_sampling) return;
    if (!collar_guard_sample_start()) s_guard_window_active = 0;
}

static void collar_guard_sample_finish(void)
{
    int32_t pin_mv = 0;
    int32_t vbat_mv;
    uint32_t now = hal_now_ms();
    bool tx_recent;
    bool adc_ok;
    s_guard_sampling = 0;
    adc_ok = (hal_vbat_adc_read_mv(&pin_mv) == 0);
    tx_recent = s_radio_touched
        && ((uint32_t)(now - s_last_radio_ms)
            < GUARD_IGNORE_AFTER_TX_MS);
    /* P31 high-Z idle whatever the read did — a stuck-LOW P31 draws
     * 1.8 uA forever, so the idle step is unconditional (and runs
     * per sub-sample, not just per window). */
    hal_vbat_en_idle();
    (void)hal_gpio_retention_unregister(PIN_VBAT_EN);
    if (adc_ok) vbat_mv = pin_mv * VBAT_DIVIDER_NUM;
    else vbat_mv = 0;
    /* Factory CAL resolution (fix #7): the pending CAL is settled
     * by THIS sample — every finish with s_cal_pending set resolves
     * it one way or the other, so it can never hang. The CAL sample
     * also went through the normal guard path below (a 3.30 V bench
     * reading judges NORMAL and sets the flash latch — correct).
     * A CAL sample abandons any guard window in flight (the window
     * is re-started by the next tick); the CAL sample itself is a
     * judged guard sample, so nothing is lost. */
    if (s_cal_pending) {
        s_cal_pending = 0;
        s_guard_window_active = 0;
        if (adc_ok) {
            guard_sample_mv(vbat_mv, now, tx_recent);
            classifier_set_battery_mv(guard_last_sample_mv());
        }
        if (!adc_ok) {
            collar_cal_reply("CAL FAIL no ADC reading, retry\r\n");
        } else if (tx_recent) {
            collar_cal_reply("CAL FAIL sample too soon after TX, retry\r\n");
        } else {
            int32_t off;
            /* Raw reading (uncalibrated): pin_mv x divider. */
            vbat_mv = pin_mv * VBAT_DIVIDER_NUM;
            if (!factory_cal_offset_for(vbat_mv, &off)) {
                char buf[80];
                (void)snprintf(buf, sizeof(buf),
                               "CAL REJECT raw=%ld mV (want 3300 +/-300), "
                               "check bench supply\r\n", (long)vbat_mv);
                collar_cal_reply(buf);
            } else {
                char buf[48];
                guard_set_cal_offset(off);
                s_store.vbat_cal_offset_mv = off;
                /* Save bypassing the guard gate: the bench supply
                 * holds the rail at a known 3.30 V, so the write
                 * cannot brown the cell out (one short SNV record).
                 * The whole record is saved (mean/median/sequence
                 * included) — harmless, and it keeps the
                 * should_save snapshot consistent. */
                if (flash_store_save(&s_store) == 0)
                    flash_store_note_saved(&s_store,
                                           hal_now_ms() / 60000u);
                (void)snprintf(buf, sizeof(buf),
                               "CAL OK offset=%+ld mV\r\n", (long)off);
                collar_cal_reply(buf);
            }
        }
        /* Radio follows the guard. In RADIO_OFF the tick handler below
         * switches the tick to the 60 s re-check cadence. */
        (void)hal_adv_enable(guard_radio_allowed() ? 1 : 0);
        s_adv_enabled = guard_radio_allowed() ? 1 : 0;
        /* Start completion (fix #5): only after the first guard sample
         * has been judged. */
        if (s_start_pending) {
            s_start_pending = 0;
            collar_start_complete();
        }
        return;
    }
    /* Guard WINDOW (fix round v4.4-fw-3, audit #3): add this
     * sub-sample to the median collector. A tx_recent sample is
     * dropped by guard_window_add() and does not count; a failed
     * ADC read counts as a dropped attempt. */
    {
        bool full = false;
        int32_t fresh_mv;
        s_win_attempts++;
        if (adc_ok)
            full = guard_window_add(vbat_mv, now, tx_recent);
        if (!full && s_win_attempts < 5) {
            /* Window not complete yet: next sub-sample in 3 s.
             * Radio and start completion wait for the judge. */
            (void)hal_timer_start(s_task_id, COLLAR_EVT_GUARD_NEXT,
                                  GUARD_WINDOW_SPACING_MS);
            return;
        }
        /* Window complete (3 sub-samples, or 5 attempts): judge
         * the median, then follow the guard. */
        s_guard_window_active = 0;
        guard_window_judge(now);
        classifier_set_battery_mv(guard_last_sample_mv());
        /* Fresh sample for a pending flash save (audit #2): this
         * sub-sample if it was clean, else the judged median
         * (seconds old, but it is the newest judged value). */
        fresh_mv = (adc_ok && !tx_recent)
            ? vbat_mv : guard_last_sample_mv();
        (void)hal_adv_enable(guard_radio_allowed() ? 1 : 0);
        s_adv_enabled = guard_radio_allowed() ? 1 : 0;
        if (s_flash_save_pending && adc_ok)
            (void)collar_flash_save_attempt(fresh_mv,
                                            hal_now_ms() / 60000u);
        if (s_start_pending) {
            s_start_pending = 0;
            collar_start_complete();
        }
    }
}

static void collar_minute_done(void)
{
    minute_summary_t m;
    int8_t temp_c = 25;
    if (!classifier_minute_summary(&m)) return;
    if (s_dw12_ok) (void)dw12_read_temp_c(&temp_c);
    classifier_set_temp_c(temp_c);
    m.temp_c = temp_c;
    m.vbat_mv = guard_last_sample_mv();
    s_store.sequence++;
    /* Retention mirror (fix round v4.5-fw-1, A4): the live sequence
     * is mirrored in RAM on every minute it advances, so a reset
     * after a long unsaved low-battery run cannot roll it back. */
    retain_seq_update(s_store.sequence);
    collar_refresh_adv(&m);
    collar_led_blink();
    /* Persist config/counters (fix #6 — NO per-minute write).
     * Save only when flash_store_should_save() says so (boot, mean
     * moved > 20 mg, flag changed, or 256 min elapsed) AND the guard
     * flash latch allows it. The store also carries the gravity mean
     * and the low-battery flag; a failed or skipped save is non-fatal
     * (RAM still holds the live values). */
    classifier_get_reference(s_store.gravity_mean_mg);
    classifier_get_median(s_store.gravity_median_mg);
    s_store.low_battery = guard_low_battery() ? 1 : 0;
    /* Persist config/counters (fix #6 — NO per-minute write, fix
     * round v4.4-fw-3 audit #2 — gated save with retry). The save
     * itself does NOT happen here: it runs in the next guard-window
     * judge (collar_flash_save_attempt), where a FRESH VBAT sample
     * (milliseconds old) and the FS free space gate it. Setting the
     * pending flag is enough — should_save() stays true until a
     * save succeeds, so a deferred save is retried on later
     * windows, never dropped. */
    if (flash_store_should_save(&s_store, hal_now_ms() / 60000u)
        && guard_flash_allowed())
        s_flash_save_pending = 1;
}

/* FIFO drain (fix #4): read whatever the DW12 holds (up to a full
 * watermark + 1), feed the classifier, and — on success — stamp
 * the last-drain time and feed the watchdog. A failed burst is
 * retried once: a single NACK / bus glitch must not drop 31
 * samples. (Caveat: if a burst aborts mid-read the chip may have
 * already popped the clocked-out samples, so the retry can
 * duplicate or drop a few — the window features tolerate a
 * handful of bad samples, and the sequence keeps advancing.)
 * Called from the INT2 event and from the tick's stall drain. */
static void collar_fifo_drain(void)
{
    uint8_t n = 0;
    int16_t xs[COLLAR_FIFO_FTH + 1], ys[COLLAR_FIFO_FTH + 1],
            zs[COLLAR_FIFO_FTH + 1];
    if (!s_dw12_ok) return;
    if (dw12_fifo_samples(&n) != 0 || n == 0) return;
    if (n > COLLAR_FIFO_FTH + 1) n = COLLAR_FIFO_FTH + 1;
    if (dw12_read_fifo(xs, ys, zs, n) != 0
        && dw12_read_fifo(xs, ys, zs, n) != 0)
        return;
    (void)classifier_feed_fifo(xs, ys, zs, n);
    s_last_fifo_ms = hal_now_ms();
    /* Watchdog (fix #4): fed only while windows are being
     * completed. The 10 s tick must NOT feed it — a 10 s feeder
     * cannot keep an 8 s watchdog alive. */
    if (s_wdt_on) hal_watchdog_kick();
    collar_minute_done();  /* no-op until 6 windows accumulate */
}

static void collar_fifo_event(void)
{
    collar_fifo_drain();
}

static void collar_tick_event(void)
{
    uint32_t now = hal_now_ms();
    s_last_tick_ms = now;

    /* DW12 retry: a collar with no accel is a beacon, not a brick.
     * (Fix round v4.5-fw-2, R1: the watchdog starts HERE, on the
     * successful retry — it was not started at start-complete
     * because the accelerometer was down, and starting it then
     * would have rebooted the collar before this retry ran.) */
    if (!s_dw12_ok) {
        if (i2c_bb_init() == 0 && dw12_init() == 0) {
            s_dw12_ok = 1;
            (void)dw12_clear_ints();  /* clear any latched sources */
            hal_watchdog_start();
            s_wdt_on = 1;
        }
    }
    /* FIFO stall drain (fix #4): INT2 is rising-edge-only, so a
     * level that stays high (or a missed edge) stalls the stream.
     * Drain here if the FIFO holds a full watermark or no FIFO
     * event has arrived for > 5 s. (If the stall lasts > 8 s the
     * watchdog resets the collar first — that is the backstop.) */
    if (s_dw12_ok) {
        uint8_t n = 0;
        if (dw12_fifo_samples(&n) == 0
            && (n >= COLLAR_FIFO_FTH
                || (uint32_t)(now - s_last_fifo_ms)
                       > COLLAR_FIFO_STALL_MS))
            collar_fifo_drain();
    }
    /* Safer: SUP_OUT (P34) is NOT polled here anymore (fix round
     * v4.4-fw-3, audit #3): the supervisor output is a level that
     * can assert briefly between 10 s polls, and a poll would miss
     * it. It is a falling-edge interrupt (COLLAR_EVT_SUP_OUT,
     * registered in collar_Init) that latches the sticky guard
     * flag — see collar_sup_out_event() below. */
    /* Tamper loop (if fitted): level read only; there is no payload
     * field for it, so it is tracked locally (diagnostic blink). */
    if (COLLAR_TAMPER_FITTED) {
        gpio_pin_e tam = collar_gpio_pin(PIN_TAMPER);
        uint8_t open;
        (void)hal_gpio_pin_init(tam, GPIO_INPUT);
        open = hal_gpio_read(tam) ? 1 : 0;
        if (open && !s_tamper_open) collar_led_blink();
        s_tamper_open = open;
    }
    collar_guard_window_start();
    /* In RADIO_OFF the tick is the 60 s re-check cadence; otherwise
     * 10 s. (The reload timer is re-armed here rather than with
     * osal_start_reload_timer so the cadence can change.) */
    (void)hal_timer_start(s_task_id, COLLAR_EVT_TICK,
                          guard_radio_allowed()
                              ? COLLAR_TICK_MS
                              : (uint32_t)GUARD_RECHECK_SEC * 1000u);
}

/* P34 supervisor falling edge (fix round v4.4-fw-3, audit #3,
 * Safer only). The interrupt latches: a SUP_OUT LOW that asserts
 * briefly between ticks cannot be missed the way the old 10 s
 * poll could miss it. Near-TX (within 150 ms of the app's last
 * radio touch) it is a battery-health FLAG (sticky in the guard);
 * away from TX it forces RADIO_OFF immediately. The flag stays
 * latched until the guard clears it — there is no payload field
 * for it, so it is a diagnostic latch the bench can read via VER. */
static void collar_sup_out_event(void)
{
    uint32_t now = hal_now_ms();
    bool near_tx = s_radio_touched
        && ((uint32_t)(now - s_last_radio_ms)
            < GUARD_IGNORE_AFTER_TX_MS);
    if (!guard_sup_out_low(near_tx, now)) return;  /* Cheapest: no-op */
    if (!guard_radio_allowed()) {
        (void)hal_adv_enable(0);
        s_adv_enabled = 0;
    }
}

/* ---- OSAL task entry points (registered by the Keil project in its
 * OSAL task table; see docs/BUILD.md). ---- */
void collar_Init(uint8_t task_id)
{
    s_task_id = task_id;
    /* Explicit static reset (fix round v4.5-fw-1, A3): on the target
     * a reset re-runs the C startup code, so every static starts at
     * its initial value — but collar_Init must establish the same
     * known state even on a warm re-initialisation, and the host
     * test boots the task several times in one process (where the
     * statics would otherwise carry over from the previous boot and
     * e.g. a stale s_adv_enabled=1 would stamp s_last_radio_ms in
     * the Init refresh and drop the first guard sample on a short
     * start delay). s_store is NOT reset here — it is loaded from
     * flash below. The retention mirror (retain_seq.c) is the ONLY
     * state that intentionally survives a reset, and it has its own
     * validity check. */
    s_dw12_ok = 0;
    s_guard_sampling = 0;
    s_last_radio_ms = 0;
    s_radio_touched = 0;
    s_adv_enabled = 0;
    s_last_tick_ms = 0;
    s_last_fifo_ms = 0;
    s_wdt_on = 0;
    s_start_pending = 0;
    s_cal_uart_on = 0;
    s_cal_pending = 0;
    s_cal_len = 0;
    s_guard_window_active = 0;
    s_win_attempts = 0;
    s_flash_save_pending = 0;
    s_have_adv = 0;
    s_tamper_open = 0;
    memset(&s_last_minute, 0, sizeof(s_last_minute));
    /* 32 kHz clock FIRST (fix round v4.4-fw-3, audit #6): the PB-03F
     * has no 32.768 kHz crystal (P16/P17 unconnected), so the RTC /
     * BLE sleep clock must be the internal RC oscillator. Must run
     * before GAP start (BLE sleep timing). */
    hal_clock_init_32k();
    (void)hal_pwrmgr_retain_all_sram();

    /* LED init (off, active-low, retention-registered) + unused
     * GPIOs pulled down (fix #2, fix #8). VBAT_EN init (direct-DDR
     * P31, fix round v4.4-fw-3 audit #1 — ends high-Z idle). */
    hal_led_init();
    hal_gpio_unused_pulldowns();
    hal_vbat_en_init();

    /* Wake on INT2 (FIFO watermark, rising) only. INT1 was removed
     * as a wake source and IRQ (fix #8): its rising edge cannot wake
     * the collar while the FIFO level stays high (review B3), and
     * nothing in the app uses it. */
    (void)hal_gpio_wakeup_enable(PIN_ACC_INT2, 1);
    (void)hal_gpio_irq_register(PIN_ACC_INT2, 1, task_id, COLLAR_EVT_FIFO);

#if COLLAR_VARIANT_SAFER
    /* P34 supervisor interrupt (fix round v4.4-fw-3, audit #3):
     * falling edge latches the sticky brown-out flag (see
     * collar_sup_out_event). First-time INPUT registration — the
     * gpio.c:238 refusal does not apply (P34 was never an output).
     * hal_gpio_unused_pulldowns() leaves P34 alone in the Safer
     * build, so this is the only P34 configuration. */
    (void)hal_gpio_irq_register(PIN_SUP_OUT, 0, task_id,
                                COLLAR_EVT_SUP_OUT);
#endif

    /* Persistent state first: it seeds the guard and the classifier. */
    (void)flash_store_load(&s_store);
    /* Sequence no-rollback (fix #6, fix round v4.4-fw-3 N2, fix round
     * v4.5-fw-1 A4): retain_seq_boot() returns the circular maximum
     * of (saved + 10080) and (mirrored + 1) when the retention
     * mirror is valid, else (saved + 10080). The +10080 jump (7 days
     * of minutes) covers an unsaved runtime of at most 7 days; the
     * mirror covers anything longer (a cell can sit below 3.33 V,
     * unsaved, for weeks). In normal operation the flash save is at
     * most ~256 min behind, so the jump wins and behaviour is
     * unchanged from fw-4. The mirror is updated here with the boot
     * sequence, so consecutive resets with no runtime between them
     * advance by 1 instead of +10080 each (the fw-3 "~7 unsaved
     * boots wrap the uint16" residual is gone). The old +1440 jump
     * only covered a 256-minute unsaved gap; it assumed a save at
     * least every 256 min, which is FALSE while the cell stays below
     * 3.33 V (the flash latch never sets, so nothing is saved) for
     * > 24 h — a reset then rolled the sequence back. The jump is
     * in uint16 arithmetic (wraps at 65536); the circular-max
     * comparison in retain_seq_boot() handles the wrap. The server
     * MUST still compare sequences with unsigned-difference
     * arithmetic, as the payload spec already states. */
    s_store.sequence = retain_seq_boot(s_store.sequence);
    retain_seq_update(s_store.sequence);
    /* Boot count: persisted by the first gated save after boot (the
     * minute path: should_save() is true while it differs). */
    s_store.boot_count = (uint16_t)(s_store.boot_count + 1u);
    guard_init(s_store.vbat_cal_offset_mv);
    classifier_init();
    classifier_set_reference(s_store.gravity_mean_mg);
    classifier_set_median(s_store.gravity_median_mg);

    /* Accelerometer: soft-reset first, then configure (dw12_init).
     * Three attempts; failure leaves s_dw12_ok = 0 and the tick
     * retries (beacon, not brick). */
    for (int attempt = 0; attempt < 3 && !s_dw12_ok; attempt++) {
        if (i2c_bb_init() == 0 && dw12_init() == 0) s_dw12_ok = 1;
        else hal_delay_us(10000);
    }
    if (s_dw12_ok) (void)dw12_clear_ints();  /* latched sources */

    /* GAP broadcaster: non-connectable, 10 s interval, off-time 0
     * (advertise continuously at the interval — the controller owns
     * the cadence; the app tick only refreshes the data). The
     * initial advert payload is built here (all-zero minute,
     * sequence from flash) but advertising stays OFF until the
     * start event (fix #5). adv_enable(0) goes BEFORE gap_start
     * so the role cannot transmit during the start delay. */
    {
        (void)hal_gap_init(task_id);
        (void)hal_gap_set_adv_type_nonconn();
        (void)hal_gap_set_off_time_ms(0);
        (void)hal_adv_set_interval_ms(COLLAR_ADV_INTERVAL_DEF_MS);
        /* Initial advert: all-zero minute (sequence from flash) so the
         * collar is visible from the first minute, before any window
         * completes. */
        {
            minute_summary_t m;
            memset(&m, 0, sizeof(m));
            m.temp_c = 25;
            m.vbat_mv = 3600;
            collar_refresh_adv(&m);  /* s_adv_enabled is 0 here (N1):
                                      * builds the payload but does
                                      * NOT stamp s_last_radio_ms */
        }
        (void)hal_adv_enable(0);
        (void)hal_gap_start();
        /* Advert-end notification (fix round v4.5-fw-1, A8 / guard
         * B7): ask the controller to post COLLAR_EVT_ADV_END to
         * this task whenever an advert finishes, so the guard's
         * 150 ms drop keys on the REAL end-of-TX time. The return
         * is ignored on purpose: if the notice cannot be enabled
         * the app keeps the old behaviour (the stamp in
         * collar_refresh_adv) and the guard is unaffected — the
         * notice is an accuracy improvement, not a dependency.
         * Bench T3 must confirm the event actually arrives once
         * per advert on hardware (the LL header alone does not
         * prove it fires for legacy advertising). */
        (void)hal_adv_end_notice_enable(task_id, COLLAR_EVT_ADV_END);
        /* N1: NO s_last_radio_ms stamp here — advertising is off,
         * and stamping would drop the first guard sample on short
         * start delays. The stamp happens in collar_refresh_adv()
         * once advertising is on. */
    }

    /* Start delay (fix #5): FNV-1a hash of the BD_ADDR + boot
     * counter, 0..10000 ms — a herd powered on together spreads
     * across the advert interval instead of colliding. The start
     * event takes one guard sample, then enables advertising,
     * starts the tick and enables the watchdog (if the
     * accelerometer is up — R1, v4.5-fw-2). If the address
     * cannot be read, the boot counter alone still spreads the
     * herd (weakly) — a failed read is a bug to fix, not a mode
     * to rely on. */
    {
        uint8_t addr[6];
        uint32_t delay_ms = start_delay_ms(
            hal_get_bd_addr(addr) == 0 ? addr : NULL,
            6, s_store.boot_count);
        (void)hal_timer_start(task_id, COLLAR_EVT_START, delay_ms);
    }

    /* Factory-cal UART (fix #7): UART0 for CAL/VER, 60 s window
     * from boot, then de-init (zero field power cost). If the init
     * fails the collar runs normally without bench cal (the guard
     * uses the stored offset, or 0). */
    if (hal_factory_uart_init(task_id, COLLAR_EVT_CAL_RX) == 0) {
        s_cal_uart_on = 1;
        (void)hal_timer_start(task_id, COLLAR_EVT_CAL_END,
                              COLLAR_CAL_WINDOW_MS);
    }
}

uint16_t collar_ProcessEvent(uint8_t task_id, uint16_t events)
{
    if (events & HAL_SYS_EVENT_MSG) {
        hal_msg_drain(task_id);
        return (uint16_t)(events ^ HAL_SYS_EVENT_MSG);
    }
    if (events & COLLAR_EVT_FIFO) {
        collar_fifo_event();
        return (uint16_t)(events ^ COLLAR_EVT_FIFO);
    }
    if (events & COLLAR_EVT_START) {
        collar_start_event();
        return (uint16_t)(events ^ COLLAR_EVT_START);
    }
    if (events & COLLAR_EVT_TICK) {
        collar_tick_event();
        return (uint16_t)(events ^ COLLAR_EVT_TICK);
    }
    if (events & COLLAR_EVT_GUARD_SETTLE) {
        collar_guard_sample_finish();
        return (uint16_t)(events ^ COLLAR_EVT_GUARD_SETTLE);
    }
    if (events & COLLAR_EVT_GUARD_NEXT) {
        collar_guard_next_event();
        return (uint16_t)(events ^ COLLAR_EVT_GUARD_NEXT);
    }
    if (events & COLLAR_EVT_SUP_OUT) {
        collar_sup_out_event();
        return (uint16_t)(events ^ COLLAR_EVT_SUP_OUT);
    }
    if (events & COLLAR_EVT_ADV_END) {
        /* Advert finished (fix round v4.5-fw-1, A8 / guard B7):
         * stamp the REAL end-of-TX time. The guard's 150 ms drop
         * keys on this stamp, so a sub-sample taken within 150 ms
         * after an advert ends is dropped as tx_recent. This
         * replaces nothing — the app-level stamp in
         * collar_refresh_adv() still runs (it is the fallback if
         * the notice is ever disabled or does not arrive); the
         * ADV_END stamp is simply the more accurate of the two,
         * and whichever is later wins. */
        s_last_radio_ms = hal_now_ms();
        s_radio_touched = 1;
        return (uint16_t)(events ^ COLLAR_EVT_ADV_END);
    }
    if (events & COLLAR_EVT_CAL_RX) {
        collar_cal_rx_event();
        return (uint16_t)(events ^ COLLAR_EVT_CAL_RX);
    }
    if (events & COLLAR_EVT_CAL_END) {
        /* 60 s factory window over (fix #7): UART off, zero field
         * power cost. A CAL already in flight still resolves in
         * the guard-sample finish (its reply is dropped — the UART
         * is down — but the offset IS applied and saved). */
        (void)hal_factory_uart_deinit();
        s_cal_uart_on = 0;
        return (uint16_t)(events ^ COLLAR_EVT_CAL_END);
    }
    if (events & COLLAR_EVT_LED_OFF) {
        hal_led_off();
        return (uint16_t)(events ^ COLLAR_EVT_LED_OFF);
    }
    return 0;
}
