/* Stub of SDK components/osal/include/OSAL_Timers.h (verified declarations only). */
#ifndef STUB_OSAL_TIMERS_H
#define STUB_OSAL_TIMERS_H
#include "types.h"
extern uint8 osal_start_timerEx(uint8 task_id, uint16 event_id, uint32 timeout_value);
extern uint8 osal_start_reload_timer(uint8 taskID, uint16 event_id, uint32 timeout_value);
extern uint8 osal_stop_timerEx(uint8 task_id, uint16 event_id);
extern uint32 osal_get_timeoutEx(uint8 task_id, uint16 event_id);
#endif
