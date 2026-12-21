#ifndef __MQ2_APP_H__
#define __MQ2_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  uint16_t raw;
  uint16_t voltage_mv;
  uint8_t dout_level;
  uint8_t concentration_percent;
  uint8_t threshold_percent;
  uint8_t alarm;
  uint8_t valid;
} mq2_app_data_t;

void mq2_app_init(void);
void mq2_app_task(void);
uint8_t mq2_app_get_snapshot(mq2_app_data_t *out);

#ifdef __cplusplus
}
#endif

#endif
