/* Stub of SDK components/driver/pwrmgr/pwrmgr.h (verified declarations only). */
#ifndef STUB_PWRMGR_H
#define STUB_PWRMGR_H
#include "types.h"
#include "gpio.h"
#include "clock.h"
typedef enum {
    MOD_NONE=0, MOD_CK802_CPU=0, MOD_DMA=3, MOD_AES=4, MOD_IOMUX=7,
    MOD_UART0=8, MOD_I2C0=9, MOD_I2C1=10, MOD_SPI0=11, MOD_SPI1=12,
    MOD_GPIO=13, MOD_QDEC=15, MOD_ADCC=17, MOD_PWM=18, MOD_SPIF=19,
    MOD_VOC=20, MOD_TIMER5=21, MOD_TIMER6=22, MOD_UART1=25,
    MOD_CP_CPU=32, MOD_BB=35, MOD_TIMER=36, MOD_WDT=37, MOD_COM=38,
    MOD_KSCAN=39, MOD_BBREG=41, MOD_TIMER1=53, MOD_TIMER2=54,
    MOD_TIMER3=55, MOD_TIMER4=56, MOD_PCLK_CACHE=64, MOD_HCLK_CACHE=65,
    MOD_USR0=96, MOD_USR1=97, MOD_USR2=98, MOD_USR3=99, MOD_USR4=100,
    MOD_USR5=101, MOD_USR6=102, MOD_USR7=103, MOD_USR8=104, MOD_SYSTEM=0xFF
} MODULE_e;
#define RET_SRAM0 BIT(0)
#define RET_SRAM1 BIT(1)
#define RET_SRAM2 BIT(2)
typedef void (*pwrmgr_Hdl_t)(void);
int hal_pwrmgr_init(void);
bool hal_pwrmgr_is_lock(MODULE_e mod);
int hal_pwrmgr_lock(MODULE_e mod);
int hal_pwrmgr_unlock(MODULE_e mod);
int hal_pwrmgr_register(MODULE_e mod, pwrmgr_Hdl_t sleepHandle, pwrmgr_Hdl_t wakeupHandle);
int hal_pwrmgr_RAM_retention(uint32_t sram);
#endif
