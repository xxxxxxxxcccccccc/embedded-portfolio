/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_MAGNETOMETER_H
#define WATCH_APP_MAGNETOMETER_H

#include "bsp_soft_i2c.h"
#include <stdint.h>

typedef struct
{
  int16_t x;
  int16_t y;
  int16_t z;
  uint8_t level;
  uint32_t sequence;
} app_magnetometer_sample_t;

// 由传感器任务调用，level 表示手表面朝上且接近水平。
uint8_t app_magnetometer_step(const bsp_soft_i2c_t *bus, uint32_t now_tick, uint8_t level);
// GUI 读取同一帧与姿势标记，sequence 用来跳过重复样本。
uint8_t app_magnetometer_get_sample(app_magnetometer_sample_t *sample);

#endif
