/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_wrist.h"
#include "FreeRTOS.h"
#include "task.h"
#include <math.h>
#include <stddef.h>

#define WRIST_ANGLE_LIMIT_RAD 0.50f

typedef enum
{
  WRIST_POSITION_UNKNOWN = 0,
  WRIST_POSITION_AWAY = 1,
  WRIST_POSITION_VIEWING = 2
} wrist_position_t;

volatile uint32_t g_wrist_position; // 最近一次有效判断的姿势，供 Watch 观察。
volatile uint32_t g_wrist_raise_count; // 本次启动后进入看表姿势的累计次数。

void app_wrist_reset_stream(void)
{
  g_wrist_position = WRIST_POSITION_UNKNOWN;
}

uint32_t app_wrist_raise_count(void)
{
  return g_wrist_raise_count;
}

uint8_t app_wrist_get_raise_count(uint32_t *count)
{
  uint8_t has_sample;
  uint32_t current_count;

  if (count == NULL)
  {
    return 0U;
  }

  // 在同一临界区读取有效状态和计数，显示更新留在临界区之外。
  taskENTER_CRITICAL();
  has_sample = (g_wrist_position != WRIST_POSITION_UNKNOWN);
  current_count = g_wrist_raise_count;
  taskEXIT_CRITICAL();

  if (has_sample != 0U)
  {
    *count = current_count;
  }
  return has_sample;
}

uint8_t app_wrist_step(int16_t raw_x, int16_t raw_y, int16_t raw_z)
{
  wrist_position_t position = WRIST_POSITION_AWAY;
  uint8_t raised;

  if ((raw_x == 0) && (raw_y == 0) && (raw_z == 0))
  {
    return 0U;
  }

  // 实物表盘朝上时 Z 为负，先区分朝上与朝下，再按原版角度范围判断。
  if (raw_z < 0)
  {
    float x = (float)raw_x;
    float y = (float)raw_y;
    float z = (float)raw_z;
    float pitch_rad = atan2f(-x, sqrtf(y * y + z * z));
    float roll_rad = atan2f(-y, -z);

    if ((fabsf(pitch_rad) <= WRIST_ANGLE_LIMIT_RAD) &&
        (fabsf(roll_rad) <= WRIST_ANGLE_LIMIT_RAD))
    {
      position = WRIST_POSITION_VIEWING;
    }
  }

  // 首个有效样本只建立姿势基线，随后只统计进入看表姿势的边沿。
  taskENTER_CRITICAL();
  raised = (g_wrist_position == WRIST_POSITION_AWAY) && (position == WRIST_POSITION_VIEWING);
  g_wrist_position = position;
  if (raised != 0U)
  {
    g_wrist_raise_count++;
  }
  taskEXIT_CRITICAL();
  return raised;
}
