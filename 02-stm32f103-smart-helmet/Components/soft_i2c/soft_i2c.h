#ifndef __SOFT_I2C_H__
#define __SOFT_I2C_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>

typedef enum
{
  SOFT_I2C_OK = 0,
  SOFT_I2C_ERROR_PARAM,
  SOFT_I2C_ERROR_ACK
} soft_i2c_status_t;

typedef struct
{
  GPIO_TypeDef *scl_port;
  uint16_t scl_pin;
  GPIO_TypeDef *sda_port;
  uint16_t sda_pin;
  uint32_t delay_us;
} soft_i2c_bus_t;

void soft_i2c_init(soft_i2c_bus_t *bus,
                   GPIO_TypeDef *scl_port,
                   uint16_t scl_pin,
                   GPIO_TypeDef *sda_port,
                   uint16_t sda_pin,
                   uint32_t delay_us);
soft_i2c_status_t soft_i2c_write_reg(soft_i2c_bus_t *bus, uint8_t dev_addr, uint8_t reg, uint8_t value);
soft_i2c_status_t soft_i2c_read_reg(soft_i2c_bus_t *bus, uint8_t dev_addr, uint8_t reg, uint8_t *value);
soft_i2c_status_t soft_i2c_read_multi(soft_i2c_bus_t *bus, uint8_t dev_addr, uint8_t reg, uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif
