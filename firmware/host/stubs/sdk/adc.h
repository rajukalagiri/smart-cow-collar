/* Stub of SDK components/driver/adc/adc.h (verified declarations only). */
#ifndef STUB_ADC_H
#define STUB_ADC_H
#include "types.h"
#include "gpio.h"
#define MAX_ADC_SAMPLE_SIZE 32
#define POLLING_MODE 0
#define INTERRUPT_MODE 1
#define CCOMPARE_MODE 2
typedef enum {
    ADC_CH0DIFF=1, ADC_CH0=2, ADC_CH1N_P11=2, ADC_CH1=3, ADC_CH1P_P23=3,
    ADC_CH1DIFF=3, ADC_CH2=4, ADC_CH2N_P24=4, ADC_CH3=5, ADC_CH2P_P14=5,
    ADC_CH2DIFF=5, ADC_CH4=6, ADC_CH3N_P15=6, ADC_CH9=7, ADC_CH3P_P20=7,
    ADC_CH3DIFF=7, ADC_CH_VOICE=8, ADC_CH_NUM=9
} adc_CH_t;
typedef struct { uint8_t channel; bool is_continue_mode; uint8_t is_differential_mode; uint8_t is_high_resolution; } adc_Cfg_t;
typedef struct { int type; adc_CH_t ch; uint16_t *data; uint8_t size; } adc_Evt_t;
typedef void (*adc_Hdl_t)(adc_Evt_t *pev);
void hal_adc_init(void);
int hal_adc_config_channel(adc_Cfg_t cfg, adc_Hdl_t evt_handler);
int hal_adc_start(uint8_t adc_mode);
int hal_adc_stop(void);
float hal_adc_value_cal(adc_CH_t ch, uint16_t *buf, uint32_t size, uint8_t high_resol, uint8_t diff_mode);
/* Polling-mode read (SDK adc.c): polls the conversion-complete IRQ
 * status and fires the configured evt_handler synchronously. The
 * SDK polling demo (adc_poilling_demo.c:258-259) calls this right
 * after hal_adc_start(POLLING_MODE); without it the handler never
 * fires (ADCC NVIC is disabled in polling mode). */
void hal_adc_value_read(adc_CH_t ch);
int hal_adc_deinit(void);
#endif
