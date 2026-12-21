/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_magnetometer.h"
#include "bsp_lsm303.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>

#define MAG_PERIOD_TICKS 200U
#define MAG_POLL_TICKS 10U
#define MAG_TIMEOUT_TICKS 200U

typedef enum
{
  MAG_PROBING,
  MAG_IDLE,
  MAG_CONVERTING,
  MAG_OFFLINE
} magnetometer_phase_t;

static magnetometer_phase_t s_phase;
static uint32_t s_phase_tick;
static uint8_t s_sample_level;

volatile uint32_t g_lsm303_mag_id;
volatile int32_t g_lsm303_mag_x;
volatile int32_t g_lsm303_mag_y;
volatile int32_t g_lsm303_mag_z;
volatile uint32_t g_lsm303_mag_sample_count;
volatile uint32_t g_lsm303_mag_sample_errors;
volatile uint32_t g_lsm303_mag_valid;
volatile uint32_t g_lsm303_mag_last_result;

uint8_t app_magnetometer_get_sample(app_magnetometer_sample_t *sample)
{
  uint8_t valid;

  if (sample == NULL)
  {
    return 0U;
  }
  taskENTER_CRITICAL();
  valid = g_lsm303_mag_valid != 0U;
  if (valid != 0U)
  {
    sample->x = (int16_t)g_lsm303_mag_x;
    sample->y = (int16_t)g_lsm303_mag_y;
    sample->z = (int16_t)g_lsm303_mag_z;
    sample->level = s_sample_level;
    sample->sequence = g_lsm303_mag_sample_count;
  }
  taskEXIT_CRITICAL();
  return valid;
}

uint8_t app_magnetometer_step(const bsp_soft_i2c_t *bus, uint32_t now_tick, uint8_t level)
{
  uint32_t elapsed = now_tick - s_phase_tick;
  bsp_lsm303_result_t result;
  uint32_t id = 0U;
  bsp_lsm303_magnetic_t sample;

  switch (s_phase)
  {
    case MAG_PROBING:
      result = bsp_lsm303_mag_initialize(bus, &id);
      g_lsm303_mag_id = id;
      if (result == BSP_LSM303_OK)
      {
        s_phase = MAG_IDLE;
        s_phase_tick = now_tick - MAG_PERIOD_TICKS;
        return 1U;
      }
      s_phase = MAG_OFFLINE;
      break;

    case MAG_IDLE:
      if (elapsed < MAG_PERIOD_TICKS)
      {
        return 1U;
      }
      result = bsp_lsm303_mag_trigger(bus);
      s_phase_tick = now_tick;
      if (result == BSP_LSM303_OK)
      {
        s_phase = MAG_CONVERTING;
        return 1U;
      }
      break;

    case MAG_CONVERTING:
      if (elapsed < MAG_POLL_TICKS)
      {
        return 1U;
      }
      result = bsp_lsm303_mag_read(bus, &sample);
      if ((result == BSP_LSM303_NOT_READY) && (elapsed < MAG_TIMEOUT_TICKS))
      {
        return 1U;
      }
      s_phase = MAG_IDLE;
      if (result == BSP_LSM303_OK)
      {
        // 临界区只发布同一帧的三轴结果，给后续指南针读一致的样本。
        taskENTER_CRITICAL();
        g_lsm303_mag_x = sample.x;
        g_lsm303_mag_y = sample.y;
        g_lsm303_mag_z = sample.z;
        s_sample_level = level;
        g_lsm303_mag_sample_count++;
        g_lsm303_mag_valid = 1U;
        g_lsm303_mag_last_result = BSP_LSM303_OK;
        taskEXIT_CRITICAL();
        return 1U;
      }
      // 失败后从当前时刻计算下次尝试时间，限制异常时的总线访问频率。
      s_phase_tick = now_tick;
      break;

    case MAG_OFFLINE:
    default:
      return 0U;
  }

  taskENTER_CRITICAL();
  g_lsm303_mag_valid = 0U;
  g_lsm303_mag_sample_errors++;
  g_lsm303_mag_last_result = result;
  taskEXIT_CRITICAL();
  return s_phase != MAG_OFFLINE;
}
