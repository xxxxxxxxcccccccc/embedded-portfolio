/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_AHT21_H
#define WATCH_BSP_AHT21_H

#include "bsp_soft_i2c.h"
#include <stdint.h>

typedef enum
{
  BSP_AHT21_OK = 0,
  BSP_AHT21_IO_ERROR = 1,
  BSP_AHT21_BUSY = 2,
  BSP_AHT21_CALIBRATION_ERROR = 3,
  BSP_AHT21_CRC_ERROR = 4
} bsp_aht21_result_t;

typedef struct
{
  int16_t temperature_x10; // 单位为 0.1 °C，保留负温度。
  uint16_t humidity_x10; // 单位为 0.1 %RH。
} bsp_aht21_sample_t;

// 上电稳定后由总线所有者调用。仅校准恢复路径有短延时。
bsp_aht21_result_t bsp_aht21_initialize(const bsp_soft_i2c_t *bus);
// 两个调用之间由 App 调度等待，读失败时保留调用方已有数据。
bsp_aht21_result_t bsp_aht21_trigger(const bsp_soft_i2c_t *bus);
bsp_aht21_result_t bsp_aht21_read_sample(const bsp_soft_i2c_t *bus, bsp_aht21_sample_t *sample);

#endif
