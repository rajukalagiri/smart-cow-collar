/* Host stub of the PHY6252 SDK watchdog driver — declarations only,
 * mirroring components/driver/watchdog/watchdog.h (read-only SDK).
 * The host never links app_main.c, so these are only needed for the
 * syntax check (make syntax-check). */
#ifndef __WATCHDOG_H__
#define __WATCHDOG_H__

#include "types.h"

#define WDG_2S   0
#define WDG_4S   1
#define WDG_8S   2
#define WDG_16S  3
#define WDG_32S  4
#define WDG_64S  5
#define WDG_128S 6
#define WDG_256S 7

void hal_watchdog_init(void);
void hal_watchdog_feed(void);
int watchdog_config(uint8 cycle);

#endif /* __WATCHDOG_H__ */
