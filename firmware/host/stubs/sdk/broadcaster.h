/* Stub of SDK components/profiles/Roles/broadcaster.h (verified declarations only). */
#ifndef STUB_BROADCASTER_H
#define STUB_BROADCASTER_H
#include "types.h"
#define GAPROLE_BD_ADDR 0x301
#define GAPROLE_ADVERT_ENABLED 0x302
#define GAPROLE_ADVERT_OFF_TIME 0x303
#define GAPROLE_ADVERT_DATA 0x304
#define GAPROLE_SCAN_RSP_DATA 0x305
#define GAPROLE_ADV_EVENT_TYPE 0x306
#define B_MAX_ADV_LEN 31
typedef void (*gapRolesStateNotify_t)(uint8_t newState);
typedef void (*gapRolesRssiRead_t)(int8_t newRSSI);
typedef struct { gapRolesStateNotify_t pfnStateChange; gapRolesRssiRead_t pfnRssiRead; } gapRolesCBs_t;
extern bStatus_t GAPRole_SetParameter(uint16 param, uint8 len, void *pValue);
extern bStatus_t GAPRole_GetParameter(uint16 param, void *pValue);
extern bStatus_t GAPRole_StartDevice(gapRolesCBs_t *pAppCallbacks);
extern void GAPRole_Init(uint8 task_id);
extern uint16 GAPRole_ProcessEvent(uint8 task_id, uint16 events);
#endif
