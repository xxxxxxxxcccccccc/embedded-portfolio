#ifndef I2C_DRIVER_H
#define I2C_DRIVER_H

#include <stddef.h>
#include <stdint.h>

void I2c_Driver_Init(void);
uint8_t I2c_Driver_WriteReg(uint8_t dev_addr, uint8_t reg_addr, const uint8_t *data, size_t length);
uint8_t I2c_Driver_ReadReg(uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, size_t length);

#endif
