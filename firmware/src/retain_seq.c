/* retain_seq.c — sequence retention mirror (fix round v4.5-fw-1, A4).
 * See retain_seq.h for the design. Portable C (no SDK calls): the
 * target placement is a section attribute + scatter file, the host
 * test is a plain static.
 */
#include "retain_seq.h"

#define RETAIN_SEQ_MAGIC 0x52455152u  /* "RSEQ" */

/* Target (Keil, ARM Compiler 5): NOINIT section so the C startup
 * code does NOT touch the mirror on a reset — it must survive a
 * watchdog / brown-out reset. `zero_init` is an ARM Compiler
 * attribute (the scatter region must ALSO be marked UNINIT, see
 * docs/BUILD.md); gcc does not know it, so it is only applied
 * under __ARMCC_VERSION. Host (gcc): a plain section attribute —
 * the variable is still zero-initialised once at process start,
 * which is the cold-boot state; the test process never restarts,
 * so the static persists across simulated boots (the model of the
 * target's UNINIT section). */
#if defined(__ARMCC_VERSION)
#define RETAIN_SEQ_ATTR __attribute__((section("RETAIN_SEQ"), zero_init))
#else
#define RETAIN_SEQ_ATTR __attribute__((section("RETAIN_SEQ")))
#endif

typedef struct {
    uint32_t magic;  /* RETAIN_SEQ_MAGIC — written LAST (commit flag) */
    uint16_t seq;    /* last live sequence mirrored */
    uint16_t crc;    /* CRC-16/CCITT-FALSE over the 2 sequence bytes */
} retain_seq_mirror_t;

static RETAIN_SEQ_ATTR retain_seq_mirror_t s_mirror;

static uint16_t retain_crc16_seq(uint16_t seq)
{
    uint8_t b[2];
    uint16_t crc = 0xFFFFu;
    int i, bit;
    b[0] = (uint8_t)(seq & 0xFFu);
    b[1] = (uint8_t)((seq >> 8) & 0xFFu);
    for (i = 0; i < 2; i++) {
        crc ^= (uint16_t)b[i] << 8;
        for (bit = 0; bit < 8; bit++)
            crc = (crc & 0x8000u)
                ? (uint16_t)((crc << 1) ^ 0x1021u)
                : (uint16_t)(crc << 1);
    }
    return crc;
}

void retain_seq_update(uint16_t seq)
{
    /* Write order matters: seq, then CRC, then magic LAST. A reset
     * between the stores leaves either the old mirror (still valid,
     * at most 1 minute stale) or a magic/CRC mismatch (invalid —
     * the boot falls back to the +10080 jump). Aligned 16/32-bit
     * stores are single instructions on Cortex-M0, so no store
     * itself can tear. */
    s_mirror.seq = seq;
    s_mirror.crc = retain_crc16_seq(seq);
    s_mirror.magic = RETAIN_SEQ_MAGIC;
}

uint8_t retain_seq_valid(void)
{
    return (s_mirror.magic == RETAIN_SEQ_MAGIC
            && s_mirror.crc == retain_crc16_seq(s_mirror.seq)) ? 1 : 0;
}

uint16_t retain_seq_mirrored(void)
{
    return retain_seq_valid() ? s_mirror.seq : 0;
}

uint16_t retain_seq_boot(uint16_t saved_seq)
{
    uint16_t jumped = (uint16_t)(saved_seq + RETAIN_SEQ_JUMP_MIN);
    uint16_t retained_next;
    if (!retain_seq_valid()) return jumped;
    retained_next = (uint16_t)(s_mirror.seq + 1u);
    /* Circular maximum: the larger value in unsigned-difference
     * terms wins (handles the uint16 wrap). In normal operation
     * the flash save is at most ~256 min behind the mirror, so
     * the jump wins and behaviour is unchanged; the mirror only
     * wins when the unsaved runtime exceeds 7 days. */
    if ((int16_t)(retained_next - jumped) > 0) return retained_next;
    return jumped;
}

void retain_seq_invalidate(void)
{
    s_mirror.magic = 0;
    s_mirror.seq = 0;
    s_mirror.crc = 0;
}
