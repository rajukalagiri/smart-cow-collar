/* collar_events.h — OSAL event bits for the collar task (app_main.c).
 *
 * Split out of app_main.c (fix round v4.4-fw-3) so the host test
 * harness (host/test_app_main.c) can drive collar_ProcessEvent()
 * with the same bit values the target uses. The bits are local to
 * this task's event table (collar_ProcessEvent); 0x8000 is
 * HAL_SYS_EVENT_MSG and is NOT a collar event.
 */
#ifndef COLLAR_EVENTS_H
#define COLLAR_EVENTS_H

#define COLLAR_EVT_FIFO          0x0001
#define COLLAR_EVT_TICK          0x0002
#define COLLAR_EVT_GUARD_SETTLE  0x0004
#define COLLAR_EVT_LED_OFF       0x0008
#define COLLAR_EVT_CAL_RX        0x0010
#define COLLAR_EVT_START         0x0020
#define COLLAR_EVT_CAL_END       0x0040
/* Fix round v4.4-fw-3 (audit #3): next sub-sample of the guard
 * window (3 s after the previous one), and the P34 supervisor
 * falling-edge interrupt (Safer only — the supervisor output can
 * assert briefly between 10 s polls, so it latches via IRQ). */
#define COLLAR_EVT_GUARD_NEXT    0x0080
#define COLLAR_EVT_SUP_OUT       0x0100
/* Fix round v4.5-fw-1 (A8, guard B7): the controller's advert-end
 * notification (LL_EXT_AdvEventNotice, SDK ll.h) posts this event
 * whenever an advert finishes, so the app can stamp the REAL
 * end-of-TX time instead of the time it asked the radio to
 * transmit. 0x0200 is free (0x8000 is HAL_SYS_EVENT_MSG). */
#define COLLAR_EVT_ADV_END       0x0200

#endif /* COLLAR_EVENTS_H */
