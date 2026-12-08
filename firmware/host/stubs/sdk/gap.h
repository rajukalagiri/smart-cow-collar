/* Stub of SDK components/ble/include/gap.h (verified declarations only). */
#ifndef STUB_GAP_H
#define STUB_GAP_H
#include "types.h"
#define GAP_ADTYPE_ADV_IND 0x00
#define GAP_ADTYPE_ADV_HDC_DIRECT_IND 0x01
#define GAP_ADTYPE_ADV_SCAN_IND 0x02
#define GAP_ADTYPE_ADV_NONCONN_IND 0x03
#define GAP_ADTYPE_ADV_LDC_DIRECT_IND 0x04
#define TGAP_LIM_DISC_ADV_INT_MIN 6
#define TGAP_LIM_DISC_ADV_INT_MAX 7
#define TGAP_GEN_DISC_ADV_INT_MIN 8
#define TGAP_GEN_DISC_ADV_INT_MAX 9
#define TGAP_CONN_ADV_INT_MIN 10
#define TGAP_CONN_ADV_INT_MAX 11
typedef uint8_t gapParamIDs_t;
extern bStatus_t GAP_SetParamValue(gapParamIDs_t paramID, uint16 paramValue);
#endif
