/* ll.h — HOST-ONLY stub for the Phyplus link-layer header
 * (components/ble/controller/ll.h). Same declarations as the real
 * SDK, used only for the -fsyntax-only check of hal_phy6252.c and
 * the host tests. NOT the SDK.
 *
 * Only the one API the firmware uses is declared here:
 * LL_EXT_AdvEventNotice (fix round v4.5-fw-1, A8). Real signature
 * (SDK ll.h:2160-2178): `llStatus_t LL_EXT_AdvEventNotice(uint8
 * taskID, uint16 taskEvent)` — "enable or disable a notification
 * to the specified task using the specified task event whenever a
 * Adv event ends. A non-zero taskEvent value is taken to be
 * 'enable', while a zero valued taskEvent is taken to be 'disable'."
 * llStatus_t is `typedef uint8 llStatus_t` (SDK ll_def.h:1434);
 * LL_STATUS_SUCCESS is 0x00.
 */
#ifndef STUB_LL_H
#define STUB_LL_H

#include "types.h"

typedef uint8 llStatus_t;

#define LL_STATUS_SUCCESS 0x00

extern llStatus_t LL_EXT_AdvEventNotice(uint8 taskID, uint16 taskEvent);

#endif /* STUB_LL_H */
