#ifndef __DHT11_APP_H__
#define __DHT11_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "dht11_driver.h"
#include <stdint.h>

typedef struct
{
  int16_t temperature_x10;
  int16_t humidity_x10;
  dht11_status_t status;
  uint8_t valid;
  uint32_t last_update_ms;
} dht11_app_data_t;

void dht11_app_init(void);
void dht11_app_task(void);
uint8_t dht11_app_get_snapshot(dht11_app_data_t *out);
dht11_status_t dht11_app_get_status(void);

#ifdef __cplusplus
}
#endif

#endif
