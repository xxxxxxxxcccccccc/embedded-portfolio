/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_MPU6050_H
#define WATCH_BSP_MPU6050_H

#include <stdint.h>
#include "bsp_soft_i2c.h"

typedef enum
{
  BSP_MPU6050_NOT_RUN = 0,
  BSP_MPU6050_ID_MATCH = 1,
  BSP_MPU6050_BUS_ERROR = 2,
  BSP_MPU6050_ID_MISMATCH = 3,
  BSP_MPU6050_TIMEBASE_ERROR = 4
} bsp_mpu6050_status_t;

typedef struct
{
  int16_t x;
  int16_t y;
  int16_t z;
} bsp_mpu6050_accel_t;

// 芯片配置和 FIFO 样本时间线共用标称采样间隔，单位为毫秒。
#define BSP_MPU6050_FIFO_SAMPLE_PERIOD_MS 20U

// 每次最多取 12 个完整样本，限制单次 I²C 占用。
#define BSP_MPU6050_FIFO_MAX_BATCH_FRAMES 12U

typedef enum
{
  BSP_MPU6050_FIFO_OK, // 批次有效，帧数可以为零。
  BSP_MPU6050_FIFO_IO_ERROR, // 通信未完成，调用方不能使用批次数据。
  BSP_MPU6050_FIFO_OVERFLOW // 可能已丢失旧字节，必须先恢复帧边界。
} bsp_mpu6050_fifo_result_t;

typedef struct
{
  uint16_t bytes_before_read; // 批读前的 FIFO 字节数，含本次留在芯片中的数据。
  uint8_t frame_count; // 本次实际读出的完整帧数。
  bsp_mpu6050_accel_t frames[BSP_MPU6050_FIFO_MAX_BATCH_FRAMES]; // 按采样先后保存三轴原始值。
} bsp_mpu6050_fifo_batch_t;

extern volatile uint32_t g_mpu6050_probe_status;
extern volatile uint32_t g_mpu6050_id;

// 仅由拥有总线的传感器任务调用。bus 为 NULL 时记录总线初始化失败。
void bsp_mpu6050_probe(const bsp_soft_i2c_t *bus);
// 唤醒芯片并配置加速度计为 ±8g，陀螺仪保持待机。返回 1 表示配置成功。
uint8_t bsp_mpu6050_start_accel(const bsp_soft_i2c_t *bus);
// 一次读取三轴。仅返回 1 时覆盖 sample，单位为原始计数。
uint8_t bsp_mpu6050_read_accel(const bsp_soft_i2c_t *bus, bsp_mpu6050_accel_t *sample);

// 加速度采样启动后，由持有总线的任务配置 50 Hz FIFO，只保存三轴。
uint8_t bsp_mpu6050_fifo_start(const bsp_soft_i2c_t *bus);
// 沿用当前采样配置。清掉残留字节后恢复采集，返回 1 表示恢复成功。
uint8_t bsp_mpu6050_fifo_restart(const bsp_soft_i2c_t *bus);
// 仅在返回 BSP_MPU6050_FIFO_OK 时使用 batch。空 FIFO 成功返回 0 帧。
bsp_mpu6050_fifo_result_t bsp_mpu6050_fifo_read(const bsp_soft_i2c_t *bus,
                                                 bsp_mpu6050_fifo_batch_t *batch);

#endif
