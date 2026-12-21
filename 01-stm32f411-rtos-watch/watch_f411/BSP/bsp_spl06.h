/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_SPL06_H
#define WATCH_BSP_SPL06_H

#include "bsp_soft_i2c.h"
#include <stdint.h>

typedef enum
{
  BSP_SPL06_OK = 0,
  BSP_SPL06_IO_ERROR = 1,
  BSP_SPL06_NOT_READY = 2,
  BSP_SPL06_ID_ERROR = 3,
  BSP_SPL06_RANGE_ERROR = 4,
  BSP_SPL06_CONFIG_ERROR = 5
} bsp_spl06_result_t;

typedef struct
{
  int32_t c00;
  int32_t c10;
  int16_t c01;
  int16_t c11;
  int16_t c20;
  int16_t c21;
  int16_t c30;
} bsp_spl06_calibration_t;

// 传感器任务独占总线。初始化成功后可复用本机的校准系数。
bsp_spl06_result_t bsp_spl06_initialize(const bsp_soft_i2c_t *bus,
                                      bsp_spl06_calibration_t *calibration, uint8_t *chip_id);
// 单次温度转换完成后才发起气压转换，等待由 App 分轮调度。
bsp_spl06_result_t bsp_spl06_start_temperature(const bsp_soft_i2c_t *bus);
bsp_spl06_result_t bsp_spl06_start_pressure(const bsp_soft_i2c_t *bus);
// 气压单位为 Pa。失败时保留调用方的值。
bsp_spl06_result_t bsp_spl06_read_pressure(const bsp_soft_i2c_t *bus,
                                         const bsp_spl06_calibration_t *calibration,
                                         uint32_t *pressure_pa);

#endif
