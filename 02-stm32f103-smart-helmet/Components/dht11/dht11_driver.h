#ifndef __DHT11_DRIVER_H__
#define __DHT11_DRIVER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>

typedef enum
{
  DHT11_STATUS_OK = 0,
  DHT11_STATUS_ERROR_PARAM,
  DHT11_STATUS_ERROR_TIMEOUT,
  DHT11_STATUS_ERROR_CHECKSUM
} dht11_status_t;

typedef struct
{
  uint8_t humidity_int;
  uint8_t humidity_dec;
  uint8_t temperature_int;
  uint8_t temperature_dec;
  int16_t humidity_x10;
  int16_t temperature_x10;
} dht11_data_t;

void dht11_driver_init_pin(GPIO_TypeDef *port, uint16_t pin);
dht11_status_t dht11_driver_read(GPIO_TypeDef *port, uint16_t pin, dht11_data_t *data);

#ifdef __cplusplus
}
#endif

#endif
