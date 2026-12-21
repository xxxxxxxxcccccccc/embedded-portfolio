/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_SOFT_I2C_H
#define WATCH_BSP_SOFT_I2C_H

#include "stm32f4xx_hal.h"

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t sda_pin;
  uint16_t scl_pin;
  uint32_t ticks_per_us;
} bsp_soft_i2c_t;

// 引脚由各自的板级模块配置为开漏输出。调用方独占本条总线。
uint8_t bsp_soft_i2c_init(bsp_soft_i2c_t *bus);
// 控制器复位后，最多补九拍时钟以释放从机仍占用的 SDA。
uint8_t bsp_soft_i2c_recover(const bsp_soft_i2c_t *bus);
// 直接传输设备报文，适用于没有寄存器地址阶段的命令式器件。
uint8_t bsp_soft_i2c_read(const bsp_soft_i2c_t *bus, uint8_t address,
                          uint8_t *bytes, uint8_t length);
uint8_t bsp_soft_i2c_write(const bsp_soft_i2c_t *bus, uint8_t address,
                           const uint8_t *bytes, uint8_t length);

// address 使用 7 位地址，失败时调用方丢弃本次输出。
uint8_t bsp_soft_i2c_read_registers(const bsp_soft_i2c_t *bus, uint8_t address,
                                   uint8_t reg, uint8_t *bytes, uint8_t length);

// address 使用 7 位地址，返回 1 表示寄存器和值都获得应答。
uint8_t bsp_soft_i2c_write_register(const bsp_soft_i2c_t *bus, uint8_t address,
                                   uint8_t reg, uint8_t value);

#endif
