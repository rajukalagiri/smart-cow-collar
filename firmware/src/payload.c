/* payload.c — 12-byte payload + 21-byte advert (fw-4: +2 collar ID).
 * Pure functions. See payload.h for the layout and the company-ID /
 * collar-ID notes.
 */
#include "payload.h"

/* Round-to-nearest division by a positive constant, then saturate. */
static int8_t sat_posture(int32_t mg)
{
    /* 0.01 g = 10 mg per LSB, round to nearest. */
    int32_t v = (mg >= 0) ? (mg + 5) / 10 : (mg - 5) / 10;
    if (v > 127) return 127;
    if (v < -128) return -128;
    return (int8_t)v;
}

static uint8_t sat_u8(int32_t v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

void payload_build(const minute_summary_t *m, uint8_t out[PAYLOAD_LEN])
{
    out[0] = sat_u8(m->eat_s);
    out[1] = sat_u8(m->rum_s);
    out[2] = sat_u8(m->rest_s);
    out[3] = sat_u8(m->walk_s);
    out[4] = (uint8_t)sat_posture(m->posture_mg[0]);
    out[5] = (uint8_t)sat_posture(m->posture_mg[1]);
    out[6] = (uint8_t)sat_posture(m->posture_mg[2]);
    /* Activity: mean VeDBA in 4 mg steps, saturating at 255 (= 1,020 mg). */
    out[7] = sat_u8(m->activity_mg / 4);
    /* Temperature: trend-only byte, passed through as int8 deg C. */
    out[8] = (uint8_t)m->temp_c;
    /* Battery: 10 mV steps above 2.5 V. */
    out[9] = sat_u8((m->vbat_mv - BATT_BYTE_BASE_MV) / BATT_BYTE_STEP_MV);
    /* Sequence, little-endian (BLE convention). */
    out[10] = (uint8_t)(m->sequence & 0xFF);
    out[11] = (uint8_t)((m->sequence >> 8) & 0xFF);
}

void payload_build_adv(const minute_summary_t *m, uint16_t collar_id,
                       uint8_t adv[PAYLOAD_ADV_DATA_LEN])
{
    adv[0] = 0x02;  /* Flags AD structure: length 2 */
    adv[1] = 0x01;  /* Flags type */
    adv[2] = 0x06;  /* LE General Discoverable + BR/EDR Not Supported */
    adv[3] = 0x11;  /* MSD AD structure: length 17 (type + 16 data) */
    adv[4] = 0xFF;  /* Manufacturer Specific Data type */
    adv[5] = 0xFF;  /* Company ID 0xFFFF, little-endian — TEST ONLY */
    adv[6] = 0xFF;
    /* Collar ID (fw-4): 2 B, little-endian, immediately after the
     * company ID. 0 = "unset" — the collar still advertises. */
    adv[7] = (uint8_t)(collar_id & 0xFF);
    adv[8] = (uint8_t)((collar_id >> 8) & 0xFF);
    payload_build(m, &adv[9]);
}
