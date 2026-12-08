/* factory_cal.h — bench calibration-offset path (fix #7, review B8).
 *
 * The VBAT divider (1M/1M, +-0.5%) plus ADC gain error put a per-unit
 * offset on the guard's VBAT reading, up to ~+-18 mV from the divider
 * alone. The offset is measured once per unit at the bench — collar
 * powered from a 3.30 V bench supply, `CAL` over UART0 — and stored
 * in flash (flash_store's vbat_cal_offset_mv). It is NOT a constant:
 * every collar gets its own value.
 *
 * This file is PORTABLE (no SDK calls): the parser and the offset
 * arithmetic are host-testable (host/test_factory_cal.c). The UART
 * plumbing lives in hal_phy6252.c (hal_factory_uart_*); the app
 * wiring (line buffer, CAL measurement trigger, flash save) lives
 * in app_main.c.
 *
 * Commands (one ASCII line each, case-insensitive, trailing
 * whitespace ignored):
 *   CAL  — measure VBAT now and set the offset so the reading
 *           becomes 3.30 V. The app triggers a guard sample; when
 *           it finishes, offset = 3300 - raw_mv. Applied only if
 *           |offset| <= 300 mV (factory_cal_offset_for); outside
 *           that the command is REJECTED (wrong supply, or a
 *           divider fault — do not store a wild offset).
 *   ID <n> — set the collar ID (fix round v4.4-fw-4, gateway plan
 *           §2.3, Raju 2026-12-03): the fixed per-device ID,
 *           1..300. The app stores it in flash (flash_store's
 *           collar_id) and confirms by reading it back. 0 is
 *           reserved for "unset" and is REJECTED as an argument;
 *           anything outside 1..300, or not a plain decimal number,
 *           is REJECTED (factory_cal_id_arg returns 0 and the
 *           stored ID is untouched). The ID is a property of the
 *           DEVICE: the collar-ID to cow mapping lives on the Pi /
 *           in the dairy app and is changed there when a collar
 *           moves — the collar is never re-flashed for a
 *           reassignment. The ID is broadcast in every advert
 *           (payload.h) and printed on the case at assembly.
 *   VER  — report firmware version + collar ID + current offset.
 *   ?    — help: same as VER plus the command list.
 * Anything else -> FACTORY_CAL_UNKNOWN (the app replies with the
 * command list). An empty line -> FACTORY_CAL_NONE (no reply).
 */
#ifndef FACTORY_CAL_H
#define FACTORY_CAL_H

#include <stdint.h>

#define FACTORY_CAL_TARGET_MV     3300  /* bench supply for CAL */
#define FACTORY_CAL_MAX_OFFSET_MV 300   /* |offset| above this: reject */

/* Collar-ID range (fix round v4.4-fw-4): 1..300. 0 is reserved for
 * "unset" (a collar that has never been assigned an ID) and is
 * never accepted as an argument. */
#define FACTORY_CAL_ID_MIN 1
#define FACTORY_CAL_ID_MAX 300

typedef enum {
    FACTORY_CAL_NONE = 0,   /* empty line — no reply */
    FACTORY_CAL_CAL,        /* measure VBAT, set the offset */
    FACTORY_CAL_SET_ID,     /* "ID <n>" — set the collar ID (v4) */
    FACTORY_CAL_VER,        /* report version + ID + offset */
    FACTORY_CAL_HELP,       /* '?' — version + ID + offset + list */
    FACTORY_CAL_UNKNOWN     /* unrecognised — reply with help */
} factory_cal_cmd_t;

/* Parse one line (NUL-terminated; NULL -> NONE). Leading/trailing
 * whitespace (space, tab, CR, LF) is ignored; the command is the
 * first token and must be the WHOLE token ("CALX" is UNKNOWN, not
 * CAL). Case-insensitive. "ID" takes exactly one decimal argument
 * ("ID 42" -> SET_ID; "ID", "ID abc", "ID 1 2" are UNKNOWN).
 * The range check is NOT done here — use factory_cal_id_arg(). */
factory_cal_cmd_t factory_cal_parse(const char *line);

/* Extract the ID argument from an "ID <n>" line (the line must
 * already have parsed as FACTORY_CAL_SET_ID, but this re-validates
 * from scratch so a caller cannot be fooled by a stale parse).
 * Returns 1 and sets *id_out if the argument is a plain decimal
 * number in FACTORY_CAL_ID_MIN..FACTORY_CAL_ID_MAX, else 0
 * (*id_out untouched). "ID 0", "ID 301", "ID abc" all return 0. */
int factory_cal_id_arg(const char *line, uint16_t *id_out);

/* offset = TARGET - raw_mv. Returns 1 and sets *offset_out if
 * |offset| <= FACTORY_CAL_MAX_OFFSET_MV, else 0 (*offset_out
 * untouched — the caller must NOT apply or store a rejected value).
 * raw_mv is the RAW (uncalibrated) VBAT reading in mV. */
int factory_cal_offset_for(int32_t raw_mv, int32_t *offset_out);

#endif /* FACTORY_CAL_H */
