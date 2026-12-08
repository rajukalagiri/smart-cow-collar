/* payload.h — 12-byte per-minute payload + 21-byte advert (v4.4-fw-4).
 *
 * Layout (v4.4-pcb/README.md §3.4 / brief §2.3):
 *   byte  0  eat seconds         1 B
 *   byte  1  rumination seconds  1 B
 *   byte  2  rest seconds        1 B
 *   byte  3  walk seconds        1 B
 *   byte  4  posture X           int8 x 0.01 g
 *   byte  5  posture Y           int8 x 0.01 g
 *   byte  6  posture Z           int8 x 0.01 g
 *   byte  7  activity            mean VeDBA in 4 mg steps (0-1,020 mg,
 *                                saturate at 255; 0.35% of adult windows
 *                                still saturate — sim §8)
 *   byte  8  temperature         int8 deg C, DW12 OUT_T, TREND-ONLY
 *                                (uncalibrated offset up to +-15 C)
 *   byte  9  battery             10 mV steps above 2.5 V
 *   byte 10-11 sequence          2 B, little-endian
 *
 * Advert (payload_build_adv): 21 bytes of the 31-byte legacy AdvData
 * (fix round v4.4-fw-4 — was 19; the collar ID adds 2 bytes, see
 * below; PAYLOAD_ADV_DATA_LEN was changed explicitly, as this
 * header demands — never silently grown):
 *   Flags:  02 01 06                         (3 B)
 *   MSD:    11 FF FF FF <id lo> <id hi> <12-byte payload>
 *                                   (18 B: Length 0x11, Type 0xFF,
 *                                    Company ID 0xFFFF little-endian,
 *                                    collar ID 2 B little-endian,
 *                                    payload)
 *   10 bytes of the 31-byte advert remain spare. A 16-bit Service
 *   UUID would cost 4 more bytes (total 25) and still fit.
 *
 * COLLAR ID (fix round v4.4-fw-4, gateway plan §2.3, Raju
 * 2026-12-03): the fixed per-device ID (1..300), stored in flash
 * (flash_store's collar_id) and set at the factory with the `ID <n>`
 * UART command (factory_cal.h). It sits IMMEDIATELY AFTER the
 * company ID and BEFORE the payload, so the 12-byte payload keeps
 * its internal layout and its offsets relative to the MSD start —
 * only the MSD as a whole is 2 bytes longer. An ID of 0 means
 * "unset" (a collar that has never been assigned an ID): it still
 * advertises, with ID bytes 0x00 0x00, and the gateway/Pi treat 0
 * as "unassigned". The ID is a property of the DEVICE, not the cow:
 * the collar-ID to cow mapping lives on the Pi / in the dairy app.
 *
 * COMPANY ID NOTE: 0xFFFF is the Bluetooth SIG test/reserved value —
 * TEST ONLY. A production collar MUST use a company ID registered to
 * the manufacturer. Do not ship 0xFFFF.
 *
 * LAYOUT NOTE (brief inconsistency, resolved here): the brief describes
 * the MSD as "company ID + 12-byte payload + 2 spare bytes". Those
 * parts sum to 16 bytes of MSD *data*, which with Length+Type would be
 * an 18-byte MSD structure and a 21-byte advert — contradicting the
 * brief's own adv[19] and "19 of 31 bytes used". The only layout
 * consistent with adv[19] is the one above: MSD structure = Length +
 * Type + Company(2) + payload(12) = 16 bytes, total 19, and there are
 * NO spare bytes inside the 19. If 2 spare bytes are wanted inside the
 * MSD, the advert becomes 21 bytes — say so explicitly and change
 * PAYLOAD_ADV_DATA_LEN; do not silently grow it.
 *   -- fw-4: that is exactly what happened. The 2 bytes are the
 *      collar ID (not spare), the advert is now 21 bytes, and
 *      PAYLOAD_ADV_DATA_LEN is 21. The note above is kept as the
 *      history of why the length changed.
 *
 * Pure functions, no hardware dependencies. The minute summary struct
 * is defined in classifier.h (the producer); this header includes it.
 */
#ifndef PAYLOAD_H
#define PAYLOAD_H

#include <stdint.h>
#include <stddef.h>
#include "classifier.h"

#define PAYLOAD_ADV_DATA_LEN 21  /* Flags 3 B + MSD structure 18 B
 * (was 19 in fw-3: +2 for the collar ID, fw-4 — see the header
 * comment; changed explicitly, never silently) */

/* Encode one minute summary into the 12-byte payload. Fields are
 * saturated to their byte ranges (activity at 255, battery at 255,
 * posture at -128..127); seconds are passed through (a full minute
 * sums to 60). */
void payload_build(const minute_summary_t *m, uint8_t out[PAYLOAD_LEN]);

/* Build the full 21-byte advert: Flags + MSD (company ID 0xFFFF,
 * TEST-ONLY — see above) + collar ID (2 B, little-endian; 0 =
 * "unset") + the 12-byte payload. The payload bytes sit at
 * adv[9..20]; the 12-byte payload layout itself is unchanged. */
void payload_build_adv(const minute_summary_t *m, uint16_t collar_id,
                       uint8_t adv[PAYLOAD_ADV_DATA_LEN]);

#endif /* PAYLOAD_H */
