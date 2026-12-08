/* Stub of SDK components/driver/clock/clock.h (verified declarations only). */
#ifndef STUB_CLOCK_H
#define STUB_CLOCK_H
#include "types.h"
typedef enum { SYS_CLK_RC_32M=0, SYS_CLK_DBL_32M=1, SYS_CLK_XTAL_16M=2, SYS_CLK_DLL_48M=3, SYS_CLK_DLL_64M=4, SYS_CLK_DLL_96M=5, SYS_CLK_8M=6, SYS_CLK_4M=7, SYS_CLK_NUM=8 } sysclk_t;
/* 32 kHz RTC clock source (SDK clock.h:45-48, verified): XTAL = 0
 * (P16/P17 input), RCOSC = 1 (internal RC — the PB-03F has no 32 kHz
 * crystal, so the firmware must select RCOSC). */
typedef enum { CLK_32K_XTAL=0, CLK_32K_RCOSC=1 } CLK32K_e;
uint32_t hal_systick(void);
uint32_t hal_ms_intv(uint32_t tick);
void WaitMs(uint32_t msecond);
void WaitUs(uint32_t wtTime);
void hal_rtc_clock_config(CLK32K_e clk32Mode);
#endif
