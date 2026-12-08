/* Stub of SDK components/osal/include/OSAL.h + OSAL_Timers.h + osal_snv.h
 * (verified declarations only). */
#ifndef STUB_OSAL_H
#define STUB_OSAL_H
#include "types.h"
#define SYS_EVENT_MSG 0x8000
extern uint8 osal_set_event(uint8 task_id, uint16 event_flag);
extern uint8 *osal_msg_receive(uint8 task_id);
extern uint8 osal_msg_deallocate(uint8 *msg_ptr);
extern void osal_start_system(void);
extern void osal_run_system(void);
#endif
