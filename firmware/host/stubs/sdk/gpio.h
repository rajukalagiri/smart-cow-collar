/* Stub of SDK components/driver/gpio/gpio.h (verified declarations only). */
#ifndef STUB_GPIO_H
#define STUB_GPIO_H
#include "types.h"
typedef enum {
    GPIO_P00=0, P0=0, GPIO_P01=1, P1=1, GPIO_P02=2, P2=2, GPIO_P03=3, P3=3,
    GPIO_P07=4, P7=4, GPIO_P09=5, P9=5, GPIO_P10=6, P10=6,
    GPIO_P11=7, P11=7, GPIO_P14=8, P14=8, GPIO_P15=9, P15=9,
    GPIO_P16=10, P16=10, GPIO_P17=11, P17=11, GPIO_P18=12, P18=12,
    GPIO_P20=13, P20=13, GPIO_P23=14, P23=14, GPIO_P24=15, P24=15,
    GPIO_P25=16, P25=16, GPIO_P26=17, P26=17, GPIO_P27=18, P27=18,
    GPIO_P31=19, P31=19, GPIO_P32=20, P32=20, GPIO_P33=21, P33=21,
    GPIO_P34=22, P34=22, GPIO_NUM=23, GPIO_DUMMY=0xff
} gpio_pin_e;
typedef enum { GPIO_INPUT=0, GPIO_OUTPUT=1 } gpio_dir_t;
typedef enum { POL_FALLING=0, POL_ACT_LOW=0, POL_RISING=1, POL_ACT_HIGH=1 } gpio_polarity_e;
typedef enum { Bit_DISABLE=0, Bit_ENABLE } bit_action_e;
typedef enum { GPIO_FLOATING=0x00, GPIO_PULL_UP_S=0x01, GPIO_PULL_UP=0x02, GPIO_PULL_DOWN=0x03 } gpio_pupd_e;
#define FLOATING GPIO_FLOATING
#define WEAK_PULL_UP GPIO_PULL_UP
#define STRONG_PULL_UP GPIO_PULL_UP_S
#define PULL_DOWN GPIO_PULL_DOWN
#define OEN GPIO_OUTPUT
#define IE GPIO_INPUT
typedef void (*gpioin_Hdl_t)(gpio_pin_e pin, gpio_polarity_e type);

/* ---- HOST STUB ONLY: fake AP_GPIO register block ----
 * Same layout as the real AP_GPIO_TypeDef (mcu_phy_bumbee.h):
 * swporta_dr 0x00, swporta_ddr 0x04, ext_porta 0x50. The stub's
 * GPIO model is register-based (like the SDK): hal_gpio_pin_init()
 * refuses INPUT on a pin already assigned OUTPUT, hal_gpio_read()
 * returns DR when the pin is an output and ext_porta when it is an
 * input — so the host tests exercise the same semantics the fast
 * path relies on (review a9). AP_GPIO is a pointer variable here
 * (on the target it is a #define to the fixed base address). */
typedef struct {
    volatile uint32_t swporta_dr;    /* 0x00 */
    volatile uint32_t swporta_ddr;   /* 0x04 */
    volatile uint32_t swporta_ctl;   /* 0x08 */
    volatile uint32_t reserved8[9];  /* 0x0C-0x2C */
    volatile uint32_t inten;         /* 0x30 */
    volatile uint32_t intmask;       /* 0x34 */
    volatile uint32_t inttype_level; /* 0x38 */
    volatile uint32_t int_polarity;  /* 0x3C */
    volatile uint32_t int_status;    /* 0x40 */
    volatile uint32_t raw_instatus;  /* 0x44 */
    volatile uint32_t debounce;      /* 0x48 */
    volatile uint32_t porta_eoi;     /* 0x4C */
    volatile uint32_t ext_porta;     /* 0x50 */
} AP_GPIO_TypeDef;
extern AP_GPIO_TypeDef *AP_GPIO;

void hal_gpio_write(gpio_pin_e pin, uint8_t en);
void hal_gpio_fast_write(gpio_pin_e pin, uint8_t en);
bool hal_gpio_read(gpio_pin_e pin);
int hal_gpio_pin_init(gpio_pin_e pin, gpio_dir_t type);
int hal_gpio_cfg_analog_io(gpio_pin_e pin, bit_action_e value);
void hal_gpio_pull_set(gpio_pin_e pin, gpio_pupd_e type);
void hal_gpio_wakeup_set(gpio_pin_e pin, gpio_polarity_e type);
int hal_gpioin_register(gpio_pin_e pin, gpioin_Hdl_t posedgeHdl, gpioin_Hdl_t negedgeHdl);
int hal_gpioin_enable(gpio_pin_e pin);
int hal_gpioin_disable(gpio_pin_e pin);
int hal_gpioretention_register(gpio_pin_e pin);
int hal_gpioretention_unregister(gpio_pin_e pin);
int hal_gpio_init(void);
extern int gpio_write(gpio_pin_e pin, uint8_t en);
#endif
