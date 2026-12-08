/* test_app_main.c — collar_Init / collar_ProcessEvent end to end on
 * the host, driving the real app_main.c against stubbed HAL
 * (host/stubs/app_stub.c) + the real guard/classifier/flash_store/
 * dw12/i2c code + the GPIO/SNV mock (hal_stub.c).
 *
 * Verifies (fix round v4.4-fw-3):
 *   N1  First guard sample is NOT dropped on a short start delay:
 *       advertising is off during Init, so collar_refresh_adv()
 *       must not stamp s_last_radio_ms; the first start-window
 *       sub-sample (delay as short as the MAC hash gives) must be
 *       accepted (window count 1 after the first settle). On the
 *       OLD code the stamp in Init put the sample inside the 150 ms
 *       ignore window and it was dropped (window count 0, flash
 *       latch never set, advertising started in default NORMAL).
 *   N2  Boot sequence jump is +10080 (7 days), incl. the uint16
 *       wrap case (60000 + 10080 = 5544).
 *   Audit #3 (guard window): 3 sub-samples spaced 3 s apart are
 *       judged by median — a single 2900 mV dip does not move the
 *       state; two all-low windows do.
 *   Audit #3 (P34): SUP_OUT falling edge latches (Safer): near-TX
 *       sets the sticky flag only; away from TX forces RADIO_OFF
 *       and disables advertising. (Cheapest: no-op.)
 *   Audit #1 (P31 via the app): after every guard reading the P31
 *       DDR bit is 0 (high-Z) — the app path, not just the HAL.
 *   Audit #2 (flash pre-write gates via the app): a save due at a
 *       minute boundary is DEFERRED while FS free space is below
 *       record+32 (the SNV record is unchanged), then RETRIED and
 *       saved on the next guard window once free space is healthy.
 *   Audit #6: hal_clock_init_32k() is called in collar_Init.
 *   (fix round v4.4-fw-4, collar ID): the factory `ID <n>` command
 *       sets the collar ID in flash and confirms by reading it back
 *       ("ID OK 42"); out-of-range IDs are rejected ("ID REJECT")
 *       and leave the stored ID untouched; VER reports the ID
 *       ("id=42"); after one minute the advert is rebuilt carrying
 *       the ID at adv[7..8] (0x2A 0x00), 21 bytes, payload still at
 *       adv[9..20]. On the OLD (fw-3) code there is no ID command,
 *       no `id=` in VER, and the advert is 19 bytes — the checks
 *       FAIL (see the fail-on-old-code note in the README FIX_LOG
 *       fw-4).
 *   (fix round v4.5-fw-1, round-3 list):
 *   A3  First guard sample on delays 0/50/104/106 ms: a sweep over
 *       (BD address, boot count) boots a fresh collar at each exact
 *       start delay and checks the first start-window sub-sample
 *       is ACCEPTED (window count 1). Delays 0/50/104 fall inside
 *       the old 150 ms drop (the old code stamped the radio in
 *       Init); 106 ms is just outside it. All four must pass.
 *   A4  Sequence retention mirror: unit-level circular-max decision
 *       (mirror wins past 7 days unsaved, jump wins inside it,
 *       wrap case, cold-boot fallback) + app-level 48 h
 *       low-battery run (no flash save while the latch is clear,
 *       mirror tracks the live sequence, warm reset does not roll
 *       back).
 *   A5  UART pins parked after the CAL window: a fresh boot, fire
 *       COLLAR_EVT_CAL_END, and check the UART de-initialised AND
 *       P9/P10 are DDR 0 with pull-down (the stub now calls the
 *       real hal_uart_pins_park, as the target does).
 *   A6/N5  Mid-burst I2C abort: NACK the read-address byte of one
 *       burst read; the app retries once, the window still
 *       completes, and the minute advances (no window lost).
 *   A8  Advert-end notice: after the notice is enabled, firing
 *       COLLAR_EVT_ADV_END stamps the real end-of-TX time, so the
 *       next guard sub-sample (45 ms later) is dropped as
 *       tx_recent (window count 0); the window then completes on
 *       its later sub-samples. On the OLD code the event is
 *       unhandled and the first sample is accepted.
 *   (fix round v4.5-fw-2, round-4 list):
 *   R1  Dead accelerometer at boot: the watchdog does NOT start
 *       (it is fed only from the drain, which returns early while
 *       DW12 is down), the collar stays up past 8 s and keeps
 *       advertising, and the watchdog starts when the tick retry
 *       brings the accelerometer up. On the OLD code the
 *       watchdog started unconditionally at start-complete and
 *       reset the collar before the 10 s retry ran.
 *   R2  First advert after boot is placeholder data (contract
 *       test): temp 25 C, battery 3600 mV, all-zero behaviour
 *       seconds, boot sequence; one real minute later the
 *       behaviour seconds sum to 60. Passes on the old code too
 *       — R2 is a gateway-plan change, not a firmware change.
 *   R4  Guard window survives a mid-window tick: three
 *       tx_recent-dropped sub-samples, a tick in the middle, then
 *       two accepted sub-samples — the window judges at attempt 5
 *       (guard_last_sample_mv() proves it). On the OLD code the
 *       tick reset the window and it never judged.
 *   R5a New collar ID is on air immediately after `ID <n>`
 *       (advert rebuilt at once, sequence unchanged). On the OLD
 *       code the advert kept the previous ID until the next
 *       minute boundary.
 * Exit 0 on pass, 1 on any failure. Build twice (see Makefile):
 * test_app_main (Cheapest) and test_app_main_safer (Safer, U6).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "collar.h"
#include "collar_events.h"
#include "guard.h"
#include "flash_store.h"
#include "retain_seq.h"
#include "start_delay.h"
#include "hal_stub.h"
#include "app_stub.h"

void collar_Init(uint8_t task_id);
uint16_t collar_ProcessEvent(uint8_t task_id, uint16_t events);

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

static uint16_t adv_sequence(void)
{
    const uint8_t *adv = app_stub_adv_payload();
    if (app_stub_adv_payload_len() < 21) return 0xFFFF;
    /* fw-4: the 12-byte payload moved to adv[9..20] (collar ID
     * occupies adv[7..8]); the sequence is payload bytes 10-11. */
    return (uint16_t)(adv[9 + 10] | (adv[9 + 11] << 8));
}

/* Fire one guard settle (advance 45 ms, deliver the event). */
static void settle_once(void)
{
    stub_advance_ms(GUARD_SETTLE_MS);
    (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_SETTLE);
}

/* Run one full guard window from its first sub-sample: the caller
 * has already fired START or TICK (sample 1 in flight). */
static void run_window(void)
{
    settle_once();
    CHECK(stub_gpio_ddr_bit(GPIO_P31) == 0,
          "P31 high-Z (DDR 0) after guard sub-sample 1");
    stub_advance_ms(GUARD_WINDOW_SPACING_MS);
    (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
    settle_once();
    stub_advance_ms(GUARD_WINDOW_SPACING_MS);
    (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
    settle_once();
}

/* Seed the SNV record, then boot. Returns the start delay (ms).
 * COLD boot: the retention mirror is invalidated first (a power
 * cycle / battery pull clears RAM on the target). Every boot in
 * this test is a cold boot unless the test says otherwise (the A4
 * warm reset boots without invalidating). */
static uint32_t boot_with_addr_sequence(const uint8_t addr[6],
                                        uint16_t sequence,
                                        uint16_t boot_count)
{
    collar_store_t st;
    retain_seq_invalidate();  /* cold boot: mirror lost */
    flash_store_defaults(&st);
    st.sequence = sequence;
    st.boot_count = boot_count;
    CHECK(flash_store_save(&st) == 0, "seed SNV record");
    app_stub_set_bd_addr(addr);
    app_stub_set_vbat_pin_mv(1800);  /* pin 1800 mV -> VBAT 3600 mV */
    app_stub_set_vbat_fail(0);
    collar_Init(1);
    return start_delay_ms(addr, 6, (uint16_t)(boot_count + 1));
}

static uint32_t boot_with_sequence(uint16_t sequence, uint16_t boot_count)
{
    uint8_t addr[6] = { 47, 0x02, 0x03, 0x04, 0x05, 0x06 };  /* FNV delay
        4 ms at boot_count 6: a SHORT start delay, so the N1 check
        below is sharp (the old code dropped the first sample on
        0-~105 ms delays) */
    return boot_with_addr_sequence(addr, sequence, boot_count);
}

/* Warm reset (fix round v4.5-fw-1, A4): reboot WITHOUT resetting
 * the stub SNV (flash is non-volatile) and WITHOUT invalidating
 * the retention mirror (a watchdog / brown-out reset keeps RAM).
 * The app stub recording is reset (fresh boot), the clock is NOT
 * (the host clock only moves forward — all app comparisons are
 * unsigned-difference, so a large clock is harmless). VBAT is
 * healthy for the post-reset start window. Advances past the
 * maximum start delay and runs the start window. */
static void boot_warm(void)
{
    app_stub_reset();
    app_stub_set_vbat_pin_mv(1800);
    collar_Init(1);
    stub_advance_ms(10000);  /* past any 0-10 s start delay */
    (void)collar_ProcessEvent(1, COLLAR_EVT_START);
    run_window();
}

/* Boot a fresh collar at an EXACT start delay (fix round v4.5-fw-1,
 * A3): search (BD address last byte, boot count) for a pair whose
 * FNV delay is exactly target_ms, then cold-boot with it. Returns
 * the delay (== target_ms). FAILs if no pair is found (the search
 * space is 500 x 256 pairs over a 0..10000 ms range, so every
 * target has ~12 hits on average). */
static uint32_t boot_with_delay_target(uint16_t target_ms,
                                       uint16_t sequence)
{
    for (uint16_t bc = 0; bc < 500; bc++) {
        for (int last = 0; last < 256; last++) {
            uint8_t addr[6] = { (uint8_t)last, 0x02, 0x03, 0x04,
                                0x05, 0x06 };
            if (start_delay_ms(addr, 6, (uint16_t)(bc + 1))
                    == target_ms) {
                stub_reset();
                app_stub_reset();
                stub_fs_set_free_size(4096);
                (void)boot_with_addr_sequence(addr, sequence, bc);
                return target_ms;
            }
        }
    }
    CHECK(0, "A3: no (addr, boot_count) gives start delay %u ms",
          (unsigned)target_ms);
    return 0;
}

/* Feed `n_drains` FIFO bursts of 31 constant samples through the
 * mock DW12 (each COLLAR_EVT_FIFO drains one burst). 125 samples
 * make one 10 s window; 6 windows make a minute. */
static void feed_fifo_drains(int n_drains)
{
    int16_t xs[31], ys[31], zs[31];
    for (int i = 0; i < 31; i++) { xs[i] = 0; ys[i] = 0; zs[i] = 1024; }
    for (int d = 0; d < n_drains; d++) {
        stub_dw12_load_fifo_samples(xs, ys, zs, 31);
        (void)collar_ProcessEvent(1, COLLAR_EVT_FIFO);
    }
}

int main(void)
{
    collar_store_t out;
    uint32_t delay_ms;

    stub_reset();
    app_stub_reset();
    stub_fs_set_free_size(4096);

    /* ---- boot 1: N2 (+10080) + clock init + P31 idle ---- */
    delay_ms = boot_with_sequence(1000, 5);
    printf("start delay: %u ms (boot_count 6)\n", (unsigned)delay_ms);
    CHECK(app_stub_clock_init_called(),
          "hal_clock_init_32k() called in collar_Init (audit #6)");
    CHECK(!app_stub_adv_enabled(),
          "advertising OFF after Init (before the start event)");
    CHECK(adv_sequence() == (uint16_t)(1000 + 10080),
          "boot sequence jump +10080: adv seq %u (want %u)",
          adv_sequence(), (1000 + 10080));
    CHECK(stub_gpio_ddr_bit(GPIO_P31) == 0,
          "P31 high-Z (DDR 0) after Init (hal_vbat_en_init)");

    /* ---- N1: first guard sample on a SHORT start delay ---- */
    stub_advance_ms(delay_ms);
    (void)collar_ProcessEvent(1, COLLAR_EVT_START);
    /* Sample 1 in flight; settle it. On the OLD code s_last_radio_ms
     * was stamped in Init, so with delay_ms < ~105 ms this sample
     * fell inside the 150 ms ignore window and was DROPPED (the
     * window count stayed 0 and the flash latch never set). */
    settle_once();
    CHECK(guard_window_count() == 1,
          "N1: first start sub-sample ACCEPTED (window count %u, "
          "want 1; old code dropped it on a %u ms delay)",
          guard_window_count(), (unsigned)delay_ms);
    CHECK(stub_gpio_ddr_bit(GPIO_P31) == 0,
          "P31 high-Z (DDR 0) after first guard sub-sample");
    stub_advance_ms(GUARD_WINDOW_SPACING_MS);
    (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
    settle_once();
    stub_advance_ms(GUARD_WINDOW_SPACING_MS);
    (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
    settle_once();
    CHECK(guard_state() == GUARD_NORMAL,
          "start window (3x3600) judges NORMAL");
    CHECK(guard_flash_allowed(),
          "start window sets the flash latch (>=3330)");
    CHECK(app_stub_adv_enabled(),
          "advertising ON after the start window judges");
    CHECK(app_stub_wdt_started(), "watchdog started at start-complete");
    CHECK(app_stub_last_timer_event() == COLLAR_EVT_TICK
          && app_stub_last_timer_ms() == COLLAR_ADV_INTERVAL_DEF_MS,
          "10 s tick armed at start-complete");

    /* ---- guard window: median rejects a single dip ---- */
    (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
    app_stub_set_vbat_pin_mv(1800);
    settle_once();  /* 3600 */
    stub_advance_ms(GUARD_WINDOW_SPACING_MS);
    (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
    app_stub_set_vbat_pin_mv(1450);  /* 2900 mV dip */
    settle_once();
    stub_advance_ms(GUARD_WINDOW_SPACING_MS);
    (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
    app_stub_set_vbat_pin_mv(1800);
    settle_once();  /* 3600 */
    CHECK(guard_state() == GUARD_NORMAL,
          "median(3600,2900,3600)=3600: stays NORMAL (dip rejected)");
    CHECK(guard_window_count() == 0, "window reset after judge");

    /* Two all-low windows -> LOW (2-consecutive-window rule). */
    for (int w = 0; w < 2; w++) {
        (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
        app_stub_set_vbat_pin_mv(1600);  /* 3200 mV */
        run_window();
    }
    CHECK(guard_state() == GUARD_LOW,
          "two all-low windows (3200) -> LOW");
    /* Recover with healthy windows. */
    for (int w = 0; w < 2; w++) {
        (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
        app_stub_set_vbat_pin_mv(1800);
        run_window();
    }
    CHECK(guard_state() == GUARD_NORMAL, "healthy windows recover NORMAL");

#if COLLAR_VARIANT_SAFER
    /* ---- P34 interrupt latch (Safer only) ---- */
    CHECK(app_stub_irq_find(PIN_SUP_OUT, 0, COLLAR_EVT_SUP_OUT),
          "P34 falling-edge IRQ registered (Safer)");
    /* Near-TX: fire SUP_OUT right after a radio touch. The minute
     * refresh below stamps the radio; fire SUP_OUT immediately.
     * Free space is low already, so the minute's pending save
     * cannot succeed early (the deferral check below needs the
     * SNV record still at seq 1000). */
    stub_fs_set_free_size(10);
    feed_fifo_drains(25);  /* 6 windows -> one minute -> refresh_adv */
    CHECK(app_stub_wdt_kicks() > 0,
          "FIFO drains ran (DW12 ok, watchdog kicked %u times)",
          (unsigned)app_stub_wdt_kicks());
    (void)collar_ProcessEvent(1, COLLAR_EVT_SUP_OUT);
    CHECK(guard_sup_flag(),
          "SUP_OUT near TX sets the sticky flag");
    CHECK(guard_state() == GUARD_NORMAL,
          "SUP_OUT near TX does not change the state");
    guard_sup_flag_clear();
    /* Away from TX: advance past the 150 ms window, then fire. */
    stub_advance_ms(10000);
    (void)collar_ProcessEvent(1, COLLAR_EVT_SUP_OUT);
    CHECK(guard_state() == GUARD_RADIO_OFF,
          "SUP_OUT away from TX forces RADIO_OFF");
    CHECK(!app_stub_adv_enabled(),
          "advertising OFF after supervisor brown-out");
    /* Recover: 60 s re-check with healthy samples. */
    stub_advance_ms(61000);
    (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
    app_stub_set_vbat_pin_mv(1800);
    run_window();
    CHECK(guard_state() == GUARD_LOW,
          "healthy re-check after RADIO_OFF resumes to LOW");
    (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
    run_window();
    CHECK(guard_state() == GUARD_NORMAL, "next window recovers NORMAL");
#else
    CHECK(!app_stub_irq_find(PIN_SUP_OUT, 0, COLLAR_EVT_SUP_OUT),
          "Cheapest: no P34 IRQ registered");
    (void)collar_ProcessEvent(1, COLLAR_EVT_SUP_OUT);
    CHECK(guard_state() == GUARD_NORMAL,
          "Cheapest: SUP_OUT event is a no-op");
    /* Free space low already, so the minute's pending save cannot
     * succeed early (see the Safer branch note). */
    stub_fs_set_free_size(10);
    feed_fifo_drains(25);  /* 6 windows -> one minute -> refresh_adv */
    CHECK(app_stub_wdt_kicks() > 0,
          "FIFO drains ran (DW12 ok, watchdog kicked %u times)",
          (unsigned)app_stub_wdt_kicks());
#endif

    /* ---- flash pre-write gates via the app (audit #2) ----
     * The minute above set s_flash_save_pending (boot_count changed
     * + latch set). Defer it with too little free FS space, then
     * retry healthy. The SNV record still holds the seeded
     * sequence (1000) until a save succeeds. */
    CHECK(flash_store_load(&out) == 0 && out.sequence == 1000,
          "before the save attempt the SNV record still holds seq 1000");
    stub_fs_set_free_size(10);  /* < record(42) + 32: would trigger GC */
    (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
    app_stub_set_vbat_pin_mv(1800);
    run_window();
    CHECK(flash_store_load(&out) == 0 && out.sequence == 1000,
          "deferred save (free=10) wrote nothing (seq still 1000)");
    stub_fs_set_free_size(4096);
    (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
    app_stub_set_vbat_pin_mv(1800);
    run_window();
    CHECK(flash_store_load(&out) == 0 && out.sequence != 1000,
          "retry after defer SAVED (seq %u, was 1000)", out.sequence);
    CHECK(out.boot_count == 6, "saved record has boot_count 6 (got %u)",
          out.boot_count);
    /* The saved mean is the live running mean: after 6 windows of
     * (0,0,1000) mg test gravity it drifts a couple of mg from the
     * G24_C seed (Y 709 -> ~708) — check it is still the G24_C
     * neighbourhood, not the old (0,0,1000) default. */
    CHECK(out.gravity_mean_mg[0] >= -70 && out.gravity_mean_mg[0] <= -66
          && out.gravity_mean_mg[1] >= 707 && out.gravity_mean_mg[1] <= 711
          && out.gravity_mean_mg[2] >= 447 && out.gravity_mean_mg[2] <= 451,
          "saved record carries the G24_C-seeded gravity mean "
          "(got %ld,%ld,%ld)",
          (long)out.gravity_mean_mg[0], (long)out.gravity_mean_mg[1],
          (long)out.gravity_mean_mg[2]);

    /* ---- N2 wrap: 60000 + 10080 wraps the uint16 ---- */
    stub_reset();
    app_stub_reset();
    stub_fs_set_free_size(4096);
    delay_ms = boot_with_sequence(60000, 2);
    CHECK(adv_sequence() == (uint16_t)(60000u + 10080u),
          "N2 wrap: adv seq %u (want %u)",
          adv_sequence(), (uint16_t)(60000u + 10080u));

    /* ---- fw-4: factory `ID` command end to end ----
     * This boot is still inside its 60 s factory UART window.
     * Feed "ID 42" and check the reply, the SNV record, and (after
     * one minute) the advert. On fw-3 code there is no ID command:
     * "ID 42" parses as UNKNOWN, the reply is the "?" help text
     * (no "ID OK"), the SNV record has no collar_id field, and the
     * advert stays 19 bytes — every check below FAILS. */
    CHECK(app_stub_uart_on(), "factory UART is up after Init (fw-4)");
    app_stub_uart_feed("ID 42\r\n");
    (void)collar_ProcessEvent(1, COLLAR_EVT_CAL_RX);
    CHECK(strstr(app_stub_uart_sent(), "ID OK 42") != NULL,
          "ID 42 reply is 'ID OK 42' (got '%s')",
          app_stub_uart_sent());
    CHECK(flash_store_load(&out) == 0 && out.collar_id == 42,
          "SNV record holds collar_id 42 after the ID set (got %u)",
          out.collar_id);
    /* Out of range: 0 is "unset" and is REJECTED; the stored ID
     * stays 42. (301 is covered by the unit test in
     * test_factory_cal.c; the app path is the same parser.) */
    app_stub_uart_sent_clear();
    app_stub_uart_feed("ID 0\r\n");
    (void)collar_ProcessEvent(1, COLLAR_EVT_CAL_RX);
    CHECK(strstr(app_stub_uart_sent(), "ID REJECT") != NULL,
          "ID 0 rejected (got '%s')", app_stub_uart_sent());
    CHECK(flash_store_load(&out) == 0 && out.collar_id == 42,
          "rejected ID 0 leaves collar_id 42 (got %u)",
          out.collar_id);
    /* VER reports the stored ID. */
    app_stub_uart_sent_clear();
    app_stub_uart_feed("VER\r\n");
    (void)collar_ProcessEvent(1, COLLAR_EVT_CAL_RX);
    CHECK(strstr(app_stub_uart_sent(), "id=42") != NULL,
          "VER reports id=42 (got '%s')", app_stub_uart_sent());
    /* Run the start window, then one minute of FIFO drains: the
     * minute refresh rebuilds the advert with the ID. */
    stub_advance_ms(delay_ms);
    (void)collar_ProcessEvent(1, COLLAR_EVT_START);
    run_window();
    CHECK(app_stub_adv_enabled(),
          "advertising ON after start-complete (fw-4)");
    feed_fifo_drains(25);  /* 6 windows -> one minute -> refresh_adv */
    {
        const uint8_t *adv = app_stub_adv_payload();
        CHECK(app_stub_adv_payload_len() == 21,
              "advert is 21 bytes after the minute (got %u)",
              app_stub_adv_payload_len());
        CHECK(adv[3] == 0x11 && adv[4] == 0xFF,
              "MSD length byte is 0x11 (17), type 0xFF (got 0x%02X)",
              adv[3]);
        CHECK(adv[7] == 0x2A && adv[8] == 0x00,
              "advert ID bytes are 0x2A 0x00 for collar 42 "
              "(got 0x%02X 0x%02X)", adv[7], adv[8]);
        /* The payload did not move: the sequence still reads from
         * adv[9+10..11] — after one minute it is 4545 (4544 + 1). */
        CHECK(adv_sequence() == 4545,
              "payload sequence reads at adv[9..20] (got %u, want 4545)",
              adv_sequence());
    }

    /* ---- v4.5-fw-1 A8: advert-end notice stamps the real TX end ----
     * The collar is running (advertising on, ID 42, seq 4545). Age
     * the app-level radio stamp past 150 ms first, so ONLY the
     * ADV_END stamp can explain a dropped sample: without the
     * notice the first sub-sample would be accepted. On the OLD
     * code COLLAR_EVT_ADV_END is unhandled (no stamp), so the
     * first sample is accepted and the count==0 check FAILS. */
    CHECK(app_stub_adv_end_notice_called(),
          "A8: collar_Init enabled the adv-end notice");
    {
        uint16_t seq_before = adv_sequence();
        stub_advance_ms(1000);  /* refresh stamp now >150 ms old */
        (void)collar_ProcessEvent(1, COLLAR_EVT_ADV_END);
        (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
        settle_once();  /* 45 ms after the advert ended */
        CHECK(guard_window_count() == 0,
              "A8: sub-sample 45 ms after ADV_END is DROPPED as "
              "tx_recent (window count %u, want 0)",
              guard_window_count());
        /* The window completes on its later sub-samples (3 s, 6 s
         * and 9 s after the advert — well past 150 ms) and judges
         * NORMAL on the healthy rail. The first sub-sample was
         * dropped, so the window needs FOUR attempts to collect
         * three (the judge runs at 3 collected or 5 attempts). */
        stub_advance_ms(GUARD_WINDOW_SPACING_MS);
        (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
        settle_once();
        CHECK(guard_window_count() == 1,
              "A8: second sub-sample accepted (count %u, want 1)",
              guard_window_count());
        stub_advance_ms(GUARD_WINDOW_SPACING_MS);
        (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
        settle_once();
        CHECK(guard_window_count() == 2,
              "A8: third sub-sample accepted (count %u, want 2)",
              guard_window_count());
        stub_advance_ms(GUARD_WINDOW_SPACING_MS);
        (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
        settle_once();
        CHECK(guard_window_count() == 0,
              "A8: window judged and reset");
        CHECK(guard_state() == GUARD_NORMAL,
              "A8: window (dropped + 3600 + 3600) judges NORMAL");
        CHECK(adv_sequence() == seq_before,
              "A8: no minute completed during the window (seq %u, "
              "was %u — a refresh stamp would confound the test)",
              adv_sequence(), seq_before);
    }

    /* ---- v4.5-fw-1 A6/N5: mid-burst I2C abort, window completes ----
     * NACK the read-address byte of ONE burst read: the first
     * dw12_read_fifo fails, the app retries once, the retry
     * succeeds, and the minute still completes (no window lost).
     * The fault fires exactly once. */
    {
        uint16_t seq_before = adv_sequence();
        stub_dw12_fail_next_read_addr();
        feed_fifo_drains(1);  /* burst aborts once, retry succeeds */
        CHECK(stub_dw12_read_addr_nack_count() == 1,
              "A6/N5: read-address NACK fired exactly once (got %lu)",
              (unsigned long)stub_dw12_read_addr_nack_count());
        feed_fifo_drains(24);  /* 25 drains total -> one minute */
        CHECK(adv_sequence() == (uint16_t)(seq_before + 1),
              "A6/N5: minute completed after the aborted burst "
              "(seq %u, want %u)",
              adv_sequence(), (uint16_t)(seq_before + 1));
    }

    /* ---- v4.5-fw-1 A5: UART pins parked after the CAL window ----
     * Fresh cold boot (still inside its 60 s factory window), then
     * fire COLLAR_EVT_CAL_END: the UART must de-initialise AND
     * P9/P10 must end DDR 0 with pull-down. On the OLD stub the
     * deinit did not call hal_uart_pins_park(), so P9 stayed an
     * output (DDR 1) and the checks FAIL. */
    {
        stub_reset();
        app_stub_reset();
        stub_fs_set_free_size(4096);
        delay_ms = boot_with_sequence(3000, 7);
        CHECK(app_stub_uart_on(),
              "A5: factory UART is up after Init");
        CHECK(stub_gpio_ddr_bit(GPIO_P09) == 1,
              "A5: P9 (TX) is an output while the UART is up "
              "(stub models the UART mux taking the pins)");
        stub_advance_ms(1000);  /* inside the 60 s window */
        (void)collar_ProcessEvent(1, COLLAR_EVT_CAL_END);
        CHECK(app_stub_uart_deinit_called(),
              "A5: CAL_END de-initialised the UART");
        CHECK(!app_stub_uart_on(), "A5: UART off after CAL_END");
        CHECK(stub_gpio_ddr_bit(GPIO_P09) == 0,
              "A5: P9 DDR 0 after CAL_END (parked)");
        CHECK(stub_gpio_ddr_bit(GPIO_P10) == 0,
              "A5: P10 DDR 0 after CAL_END (parked)");
        CHECK(stub_pin_pull(GPIO_P09) == GPIO_PULL_DOWN,
              "A5: P9 pull-down after CAL_END (got %d)",
              stub_pin_pull(GPIO_P09));
        CHECK(stub_pin_pull(GPIO_P10) == GPIO_PULL_DOWN,
              "A5: P10 pull-down after CAL_END (got %d)",
              stub_pin_pull(GPIO_P10));
        (void)delay_ms;
    }

    /* ---- v4.5-fw-1 A3: first guard sample on delays 0/50/104/106 ms ----
     * Boot a fresh collar at each exact start delay and check the
     * first start-window sub-sample is ACCEPTED. Delays 0/50/104
     * fall inside the old 150 ms drop (sample at delay+45 ms);
     * 106 ms is just outside it. On the OLD code (radio stamped
     * in Init) the 0/50/104 boots drop the first sample (window
     * count 0) and the checks FAIL. */
    {
        static const uint16_t delays_ms[4] = { 0, 50, 104, 106 };
        for (int i = 0; i < 4; i++) {
            uint16_t target = delays_ms[i];
            uint32_t d = boot_with_delay_target(target, 4000 + target);
            CHECK(d == target, "A3: booted at delay %u ms", target);
            stub_advance_ms(d);
            (void)collar_ProcessEvent(1, COLLAR_EVT_START);
            settle_once();
            CHECK(guard_window_count() == 1,
                  "A3: first start sub-sample ACCEPTED on a %u ms "
                  "delay (window count %u, want 1)",
                  (unsigned)target, guard_window_count());
        }
    }

    /* ---- v4.5-fw-1 A4: sequence retention mirror ----
     * Unit-level circular-max decision (fast, no app): the mirror
     * wins only when the unsaved runtime exceeds the 7-day jump. */
    retain_seq_invalidate();
    CHECK(retain_seq_boot(5000) == (uint16_t)(5000u + 10080u),
          "A4: cold boot (mirror invalid) uses the +10080 jump");
    CHECK(!retain_seq_valid(), "A4: mirror invalid after invalidate");
    retain_seq_update((uint16_t)(5000u + 100u));  /* 100 min runtime */
    CHECK(retain_seq_valid(), "A4: mirror valid after update");
    CHECK(retain_seq_boot(5000) == (uint16_t)(5000u + 10080u),
          "A4: 100 min unsaved — the +10080 jump still wins");
    retain_seq_update((uint16_t)(5000u + 14400u));  /* 10 days runtime */
    CHECK(retain_seq_boot(5000) == (uint16_t)(5000u + 14401u),
          "A4: 10 days unsaved — the mirror wins "
          "(got %u, want %u)",
          retain_seq_boot(5000), (uint16_t)(5000u + 14401u));
    retain_seq_update((uint16_t)(60000u + 14000u));  /* wrap case */
    CHECK(retain_seq_boot(60000) == (uint16_t)(60000u + 14001u),
          "A4: wrap case — mirror wins circularly "
          "(got %u, want %u)",
          retain_seq_boot(60000), (uint16_t)(60000u + 14001u));
    retain_seq_invalidate();

    /* App-level: 48 h low-battery run, then a warm reset.
     * Cold boot, healthy start window, 3 healthy minutes (the
     * first minute's save persists the boot record), then LOW
     * (VBAT 3200 mV, latch clear) for 48 h with no flash save,
     * then a warm reset. */
    {
        uint16_t saved_seq, live_seq;
        stub_reset();
        app_stub_reset();
        stub_fs_set_free_size(4096);
        delay_ms = boot_with_sequence(5000, 10);
        stub_advance_ms(delay_ms);
        (void)collar_ProcessEvent(1, COLLAR_EVT_START);
        run_window();
        CHECK(guard_state() == GUARD_NORMAL
              && guard_flash_allowed(),
              "A4: start window healthy, latch set");
        feed_fifo_drains(25 * 3);  /* 3 healthy minutes */
        /* Run a guard window so the pending save executes. The
         * first sub-sample can be dropped as tx_recent (the last
         * minute refresh stamped the radio at this same clock),
         * so the window may need up to 5 attempts to judge — drive
         * sub-samples until the SNV record shows the save (at most
         * 4 extra attempts), then stop. */
        (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
        app_stub_set_vbat_pin_mv(1800);
        settle_once();
        for (int i = 0; i < 4; i++) {
            if (flash_store_load(&out) == 0
                && out.sequence == adv_sequence())
                break;
            stub_advance_ms(GUARD_WINDOW_SPACING_MS);
            (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
            settle_once();
        }
        CHECK(flash_store_load(&out) == 0
              && out.sequence == adv_sequence(),
              "A4: boot record saved after the healthy minutes "
              "(SNV seq %u, live %u)", out.sequence, adv_sequence());
        saved_seq = out.sequence;
        /* Go LOW: two all-low windows clear the flash latch. */
        app_stub_set_vbat_pin_mv(1600);  /* 3200 mV */
        for (int w = 0; w < 2; w++) {
            (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
            run_window();
        }
        CHECK(guard_state() == GUARD_LOW && !guard_flash_allowed(),
              "A4: LOW state, flash latch clear");
        live_seq = adv_sequence();
        CHECK(retain_seq_mirrored() == live_seq,
              "A4: mirror tracks the live sequence before the low "
              "run (mirror %u, live %u)",
              retain_seq_mirrored(), live_seq);
        /* 48 h low: 2880 minutes, no TICK (the guard stays LOW,
         * the latch stays clear, so no save can happen). */
        for (int m = 0; m < 2880; m++) feed_fifo_drains(25);
        CHECK(flash_store_load(&out) == 0
              && out.sequence == saved_seq,
              "A4: NO flash save during 48 h low (SNV seq %u, "
              "was %u)", out.sequence, saved_seq);
        /* 25 drains of 31 samples = 775 samples per iteration =
         * 6.2 windows, so 2880 iterations complete 2976 minutes
         * (the 0.2 window per iteration carries over), not 2880. */
        CHECK(adv_sequence() == (uint16_t)(live_seq + 2976),
              "A4: live sequence advanced 48 h (%u, want %u)",
              adv_sequence(), (uint16_t)(live_seq + 2976));
        CHECK(retain_seq_mirrored() == adv_sequence(),
              "A4: mirror tracked all 48 h (mirror %u, live %u)",
              retain_seq_mirrored(), adv_sequence());
        /* Warm reset: the mirror survives, the SNV record does
         * not change. The +10080 jump still wins here (the flash
         * is only ~2880 min behind) — no rollback either way —
         * and the boot sequence is saved+10080. */
        boot_warm();
        CHECK(adv_sequence() == (uint16_t)(saved_seq + 10080u),
              "A4: warm reset after 48 h low — no rollback "
              "(seq %u, want saved+10080 = %u)",
              adv_sequence(), (uint16_t)(saved_seq + 10080u));
        CHECK(adv_sequence() > (uint16_t)(live_seq + 2976),
              "A4: boot sequence is ahead of the pre-reset live "
              "sequence");
        CHECK(retain_seq_mirrored() == adv_sequence(),
              "A4: mirror holds the boot sequence after the warm "
              "reset");
    }

    /* ---- v4.5-fw-2 R1: dead accelerometer must NOT reboot the collar ----
     * NACK the accelerometer at boot (WHO_AM_I reads 0x00, so all 3
     * Init attempts fail and s_dw12_ok stays 0). The watchdog must
     * NOT start — on the OLD code it started unconditionally at
     * start-complete and, never fed (the drain returns early while
     * DW12 is down), would reset the collar at 8 s, before the
     * 10 s tick retry ever ran. The collar must stay up past 8 s,
     * keep advertising, and start the watchdog when the tick retry
     * brings the accelerometer up. */
    {
        stub_reset();
        app_stub_reset();
        stub_fs_set_free_size(4096);
        stub_dw12_set_reg(0x0F, 0x00);  /* WHO_AM_I mismatch */
        delay_ms = boot_with_sequence(7000, 12);
        CHECK(!app_stub_wdt_started(),
              "R1: watchdog NOT started at Init with DW12 down");
        stub_advance_ms(delay_ms);
        (void)collar_ProcessEvent(1, COLLAR_EVT_START);
        run_window();
        CHECK(guard_state() == GUARD_NORMAL,
              "R1: start window judges NORMAL with DW12 down");
        CHECK(app_stub_adv_enabled(),
              "R1: advertising ON with DW12 down (beacon, not brick)");
        CHECK(!app_stub_wdt_started(),
              "R1: watchdog still NOT started after start-complete "
              "with DW12 down (old code started it here)");
        /* Stay up past the 8 s watchdog: three ticks (30 s) with
         * DW12 still down. The collar must keep ticking (guard
         * windows keep running) and the watchdog must stay off. */
        for (int t = 0; t < 3; t++) {
            stub_advance_ms(10000);
            (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
            CHECK(!app_stub_wdt_started(),
                  "R1: watchdog still off after tick %d with DW12 "
                  "down (old code: started at start-complete)",
                  t + 1);
            CHECK(app_stub_adv_enabled(),
                  "R1: still advertising after tick %d with DW12 "
                  "down", t + 1);
        }
        /* The accelerometer answers again: the next tick's retry
         * succeeds and the watchdog starts there. */
        stub_dw12_set_reg(0x0F, 0x44);  /* WHO_AM_I correct */
        stub_advance_ms(10000);
        (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
        CHECK(app_stub_wdt_started(),
              "R1: watchdog started when the tick retry brought "
              "DW12 up");
        /* ... and normal operation resumes: FIFO drains feed the
         * watchdog. */
        feed_fifo_drains(1);
        CHECK(app_stub_wdt_kicks() > 0,
              "R1: FIFO drains kick the watchdog once DW12 is up "
              "(kicks %u)", (unsigned)app_stub_wdt_kicks());
        stub_dw12_set_reg(0x0F, 0x44);  /* restore the mock */
    }

    /* ---- v4.5-fw-2 R2: first advert after boot is placeholder data
     * (contract test — pins what the gateway discard rule relies
     * on; it passes on the old code too, because R2 is a
     * gateway-plan change, not a firmware change) ----
     * Boot, read the first advert before the start event: it must
     * be the placeholder (temp 25 C, battery 3600 mV, all-zero
     * behaviour seconds) with the boot sequence. One real minute
     * later the advert must carry real data (behaviour seconds sum
     * to 60). */
    {
        const uint8_t *adv;
        stub_reset();
        app_stub_reset();
        stub_fs_set_free_size(4096);
        delay_ms = boot_with_sequence(8000, 13);
        adv = app_stub_adv_payload();
        CHECK(app_stub_adv_payload_len() == 21,
              "R2: first advert is 21 bytes (got %u)",
              app_stub_adv_payload_len());
        CHECK(adv[9 + 8] == 25,
              "R2: placeholder temp byte is 25 C (got %d)",
              (int)(int8_t)adv[9 + 8]);
        CHECK(adv[9 + 9] == 110,
              "R2: placeholder battery byte is 110 (3600 mV, "
              "got %u)", adv[9 + 9]);
        CHECK(adv[9 + 0] == 0 && adv[9 + 1] == 0 && adv[9 + 2] == 0
              && adv[9 + 3] == 0,
              "R2: placeholder behaviour seconds are all zero");
        CHECK(adv_sequence() == (uint16_t)(8000u + 10080u),
              "R2: placeholder carries the boot sequence %u",
              adv_sequence());
        stub_advance_ms(delay_ms);
        (void)collar_ProcessEvent(1, COLLAR_EVT_START);
        run_window();
        feed_fifo_drains(25);  /* 6 windows -> one minute */
        adv = app_stub_adv_payload();
        CHECK(adv_sequence() == (uint16_t)(8000u + 10080u + 1u),
              "R2: one minute later the sequence advanced by 1 "
              "(got %u)", adv_sequence());
        CHECK((unsigned)adv[9 + 0] + adv[9 + 1] + adv[9 + 2]
              + adv[9 + 3] == 60,
              "R2: one minute later the behaviour seconds sum to "
              "60 (got %u)",
              (unsigned)adv[9 + 0] + adv[9 + 1] + adv[9 + 2]
              + adv[9 + 3]);
    }

    /* ---- v4.5-fw-2 R4: a guard window survives a tick mid-collection ----
     * Drop the first three sub-samples as tx_recent (ADV_END just
     * before each settle), so the window needs all 5 attempts
     * (~12 s) and a tick lands in the middle of it. On the OLD
     * code the tick reset the window (collector + attempts) and
     * it never judged; on the NEW code the tick leaves a running
     * window alone and it judges at attempt 5. The judged value
     * is 3200 mV (distinctive — the start window was 3600), so
     * guard_last_sample_mv() proves a judge ran. */
    {
        stub_reset();
        app_stub_reset();
        stub_fs_set_free_size(4096);
        delay_ms = boot_with_sequence(9000, 14);
        stub_advance_ms(delay_ms);
        (void)collar_ProcessEvent(1, COLLAR_EVT_START);
        run_window();
        CHECK(guard_state() == GUARD_NORMAL,
              "R4: start window judges NORMAL (setup)");
        app_stub_set_vbat_pin_mv(1600);  /* 3200 mV */
        (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
        /* Attempt 1: dropped. */
        (void)collar_ProcessEvent(1, COLLAR_EVT_ADV_END);
        settle_once();
        CHECK(guard_window_count() == 0,
              "R4: sub-sample 1 dropped as tx_recent (count %u)",
              guard_window_count());
        /* Attempt 2: dropped. */
        stub_advance_ms(GUARD_WINDOW_SPACING_MS);
        (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
        (void)collar_ProcessEvent(1, COLLAR_EVT_ADV_END);
        settle_once();
        CHECK(guard_window_count() == 0,
              "R4: sub-sample 2 dropped as tx_recent (count %u)",
              guard_window_count());
        /* Attempt 3: dropped. */
        stub_advance_ms(GUARD_WINDOW_SPACING_MS);
        (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
        (void)collar_ProcessEvent(1, COLLAR_EVT_ADV_END);
        settle_once();
        CHECK(guard_window_count() == 0,
              "R4: sub-sample 3 dropped as tx_recent (count %u)",
              guard_window_count());
        /* Mid-window tick (~6 s in): on the OLD code this reset
         * the collector and the attempts. */
        (void)collar_ProcessEvent(1, COLLAR_EVT_TICK);
        /* Attempt 4: accepted. */
        stub_advance_ms(GUARD_WINDOW_SPACING_MS);
        (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
        settle_once();
        CHECK(guard_window_count() == 1,
              "R4: sub-sample 4 accepted after the mid-window tick "
              "(count %u, want 1)", guard_window_count());
        /* Attempt 5: accepted — the window judges (2 samples). */
        stub_advance_ms(GUARD_WINDOW_SPACING_MS);
        (void)collar_ProcessEvent(1, COLLAR_EVT_GUARD_NEXT);
        settle_once();
        CHECK(guard_window_count() == 0,
              "R4: window judged at attempt 5 (count %u, want 0)",
              guard_window_count());
        CHECK(guard_last_sample_mv() == 3200,
              "R4: the judged value is the window's 3200 mV "
              "(got %ld — the old code never judged this window)",
              (long)guard_last_sample_mv());
    }

    /* ---- v4.5-fw-2 R5a: new collar ID is on air immediately ----
     * Set the ID and read the advert at once — no minute advance.
     * On the OLD code the advert kept the previous ID until the
     * next minute boundary. */
    {
        const uint8_t *adv;
        stub_reset();
        app_stub_reset();
        stub_fs_set_free_size(4096);
        delay_ms = boot_with_sequence(10000, 15);
        app_stub_uart_feed("ID 77\r\n");
        (void)collar_ProcessEvent(1, COLLAR_EVT_CAL_RX);
        CHECK(strstr(app_stub_uart_sent(), "ID OK 77") != NULL,
              "R5a: ID 77 reply is 'ID OK 77' (got '%s')",
              app_stub_uart_sent());
        adv = app_stub_adv_payload();
        CHECK(adv[7] == 0x4D && adv[8] == 0x00,
              "R5a: advert carries the new ID 77 immediately "
              "(got 0x%02X 0x%02X)", adv[7], adv[8]);
        CHECK(adv_sequence() == (uint16_t)(10000u + 10080u),
              "R5a: the sequence is unchanged by the ID refresh "
              "(got %u)", adv_sequence());
        (void)delay_ms;
    }

    if (failures == 0) printf("RESULT: PASS — app_main (v4.5-fw-2)\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
