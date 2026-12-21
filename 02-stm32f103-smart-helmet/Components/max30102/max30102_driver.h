#ifndef __MAX30102_DRIVER_H__
#define __MAX30102_DRIVER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "soft_i2c.h"
#include <stdint.h>

typedef enum
{
  MAX30102_STATUS_OK = 0,
  MAX30102_STATUS_ERROR_PARAM,
  MAX30102_STATUS_ERROR_I2C,
  MAX30102_STATUS_ERROR_ID,
  MAX30102_STATUS_ERROR_TIMEOUT,
  MAX30102_STATUS_ERROR_NO_DATA
} max30102_status_t;

typedef struct
{
  uint32_t red;
  uint32_t ir;
} max30102_sample_t;

typedef struct
{
  soft_i2c_bus_t *bus;
  uint8_t initialized;
} max30102_driver_t;

max30102_status_t max30102_driver_init(max30102_driver_t *driver, soft_i2c_bus_t *bus);
max30102_status_t max30102_driver_get_available(max30102_driver_t *driver, uint8_t *available);
max30102_status_t max30102_driver_read_sample(max30102_driver_t *driver, max30102_sample_t *sample);
max30102_status_t max30102_driver_clear_fifo(max30102_driver_t *driver);

#ifdef __cplusplus
}
#endif

#endif
