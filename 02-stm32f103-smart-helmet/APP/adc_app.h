#ifndef __ADC_APP_H__
#define __ADC_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  uint16_t mq2_raw;
  uint8_t mq2_dout_level;
  uint8_t adc_ready;
} adc_app_data_t;

void adc_app_init(void);
void adc_app_task(void);

uint16_t adc_app_get_mq2_raw(void);
uint8_t adc_app_get_mq2_dout_level(void);
uint8_t adc_app_get_snapshot(adc_app_data_t *out);
uint16_t adc_app_raw_to_mv(uint16_t raw);

#ifdef __cplusplus
}
#endif

#endif
