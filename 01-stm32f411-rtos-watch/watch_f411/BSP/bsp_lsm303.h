/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_LSM303_H
#define WATCH_BSP_LSM303_H

#include "bsp_soft_i2c.h"
#include <stdint.h>

// ±4 gauss 档的三轴典型灵敏度，单位为计数/gauss。
#define BSP_LSM303_XY_COUNTS_PER_GAUSS 450
#define BSP_LSM303_Z_COUNTS_PER_GAUSS 400

typedef enum
{
  BSP_LSM303_OK = 0,
  BSP_LSM303_IO_ERROR = 1,
  BSP_LSM303_NOT_READY = 2,
  BSP_LSM303_ID_ERROR = 3,
  BSP_LSM303_RANGE_ERROR = 4,
  BSP_LSM303_CONFIG_ERROR = 5
} bsp_lsm303_result_t;

typedef struct
{
  int16_t x;
  int16_t y;
  int16_t z;
} bsp_lsm303_magnetic_t;

// 只访问磁力计地址。总线由传感器任务独占。
bsp_lsm303_result_t bsp_lsm303_mag_initialize(const bsp_soft_i2c_t *bus, uint32_t *id);
bsp_lsm303_result_t bsp_lsm303_mag_trigger(const bsp_soft_i2c_t *bus);
// 三轴以有符号原始计数返回，读失败时保留调用方的数据。
bsp_lsm303_result_t bsp_lsm303_mag_read(const bsp_soft_i2c_t *bus, bsp_lsm303_magnetic_t *sample);

#endif
