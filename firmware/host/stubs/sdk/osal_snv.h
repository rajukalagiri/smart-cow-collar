/* Stub of SDK components/osal/include/osal_snv.h (verified declarations only). */
#ifndef STUB_OSAL_SNV_H
#define STUB_OSAL_SNV_H
#include "types.h"
typedef uint8 osalSnvId_t;
typedef uint8 osalSnvLen_t;
extern uint8 osal_snv_init(void);
extern uint8 osal_snv_read(osalSnvId_t id, osalSnvLen_t len, void *pBuf);
extern uint8 osal_snv_write(osalSnvId_t id, osalSnvLen_t len, void *pBuf);
extern uint8 osal_snv_compact(uint8 threshold);
#endif
