/* retain_seq.h — sequence retention mirror (fix round v4.5-fw-1, A4).
 *
 * Problem (round-3 list A4 / review N2 residual): the +10080 boot jump
 * (7 days of minutes, fw-3) covers an unsaved runtime of at most 7 days.
 * While the cell stays below 3.33 V the flash latch never sets, so
 * nothing is saved — and a cell can sit in LOW for WEEKS (the ER14505
 * has a long flat tail). A reset after >7 days of unsaved runtime
 * rolls the sequence BACK (saved + 10080 < the true sequence), and the
 * gateway then sees duplicate/confused sequence numbers. The jump
 * alone cannot fix this: the rollback is the runtime minutes,
 * regardless of jump size.
 *
 * Fix: mirror the live sequence in RAM on every minute it advances.
 * The mirror is a 8-byte struct (magic + sequence + CRC-16) that the
 * target keeps in a NO-INIT RAM section (see retain_seq.c): it
 * survives a watchdog / brown-out reset (the battery stays fitted,
 * SRAM stays powered) but NOT a power cycle (battery pull / reed
 * cycle clears RAM — the magic/CRC then fail and the boot falls back
 * to the +10080 jump, i.e. exactly the fw-4 behaviour). On boot the
 * sequence is the circular maximum of (saved + 10080) and
 * (mirrored + 1): in normal operation the flash save is at most
 * ~256 min behind, so the jump wins and behaviour is unchanged; the
 * mirror only wins when the unsaved runtime exceeds 7 days — the
 * case the jump cannot cover. A second benefit: consecutive resets
 * with no runtime between them now advance the sequence by 1 instead
 * of +10080 each, so the "~7 unsaved boots wrap the uint16" residual
 * from fw-3 is gone too.
 *
 * Target placement (Keil): the mirror MUST live in a scatter-file
 * execution region marked UNINIT, or the C startup code zeroes it on
 * every reset and the mirror is always invalid (graceful degradation:
 * the boot falls back to the +10080 jump — no worse than fw-4, but
 * the >7-day case is NOT fixed). See docs/BUILD.md "Retention mirror
 * (Keil scatter step)". The mirror must also sit in a SRAM bank that
 * stays powered in deep sleep — the same banks the OSAL task state
 * already relies on, so no new retention call is needed (the SDK
 * sleep-retention API, hal_pwrmgr_RAM_retention(), selects banks for
 * sleep; the app's own statics already survive sleep, and the mirror
 * lives beside them).
 *
 * Host: the mirror is a plain static in the test process (which does
 * not restart between simulated boots — that IS the model of the
 * target's UNINIT section). retain_seq_invalidate() simulates a
 * power cycle / cold boot (mirror lost). The host test boots are
 * cold boots by default (test_app_main.c invalidates in
 * boot_with_sequence); the A4 warm-reset test boots without
 * invalidating.
 */
#ifndef RETAIN_SEQ_H
#define RETAIN_SEQ_H

#include <stdint.h>

/* Boot jump (fw-3 N2): 7 days of minutes. */
#define RETAIN_SEQ_JUMP_MIN 10080u

/* Mirror the live sequence (call every minute it advances, and once
 * at boot with the computed boot sequence). */
void retain_seq_update(uint16_t seq);

/* Boot sequence from the last SAVED sequence: the circular maximum
 * of (saved + 10080) and (mirrored + 1) when the mirror is valid,
 * else (saved + 10080). Circular comparison: the larger value in
 * unsigned-difference terms wins, so a uint16 wrap is handled. */
uint16_t retain_seq_boot(uint16_t saved_seq);

/* Invalidate the mirror (power cycle / cold boot). Test helper; on
 * the target a real power loss does this by clearing RAM. */
void retain_seq_invalidate(void);

/* Diagnostics (host tests): is the mirror currently valid, and what
 * sequence does it hold (0 when invalid)? */
uint8_t retain_seq_valid(void);
uint16_t retain_seq_mirrored(void);

#endif /* RETAIN_SEQ_H */
