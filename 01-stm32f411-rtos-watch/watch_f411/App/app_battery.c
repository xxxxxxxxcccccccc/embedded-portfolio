/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_battery.h"
#include "bsp_power.h"
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>

#define BATTERY_INTERVAL_MS 1000U
#define BATTERY_WINDOW_SIZE 8U
#define BATTERY_FAILURE_LIMIT 3U
#define BATTERY_MIN_READING_MV 2500U
#define BATTERY_MAX_READING_MV 4500U

typedef struct
{
  uint16_t mv;
  uint8_t percent;
} battery_level_t;

// 用参考手表的电压档位插值，作为首轮显示估算。
static const battery_level_t s_levels[] = {
  {3450U, 0U}, {3680U, 10U}, {3740U, 20U}, {3770U, 30U},
  {3790U, 40U}, {3820U, 50U}, {3870U, 60U}, {3920U, 70U},
  {3980U, 80U}, {4060U, 90U}, {4200U, 100U}
};

volatile uint32_t g_battery_adc_raw;
volatile uint32_t g_battery_mv;
volatile uint32_t g_battery_percent;
volatile uint32_t g_battery_available;
volatile uint32_t g_battery_sample_count;
volatile uint32_t g_battery_errors;

static uint32_t s_last_poll_ms;
static uint32_t s_window_sum;
static uint16_t s_window[BATTERY_WINDOW_SIZE];
static uint8_t s_window_count;
static uint8_t s_next_sample;
static uint8_t s_polled;
static uint8_t s_failures;

static uint8_t estimate_percent(uint16_t millivolts)
{
  size_t i;

  if (millivolts <= s_levels[0].mv)
  {
    return s_levels[0].percent;
  }
  for (i = 1U; i < sizeof(s_levels) / sizeof(s_levels[0]); i++)
  {
    if (millivolts <= s_levels[i].mv)
    {
      const battery_level_t *low = &s_levels[i - 1U];
      const battery_level_t *high = &s_levels[i];
      uint32_t span = (uint32_t)(high->mv - low->mv);
      uint32_t offset = (uint32_t)(millivolts - low->mv);
      uint32_t rise = (uint32_t)(high->percent - low->percent);

      return (uint8_t)(low->percent + (offset * rise + span / 2U) / span);
    }
  }
  return s_levels[i - 1U].percent;
}

static void record_failure(void)
{
  g_battery_errors++;
  if (s_failures < BATTERY_FAILURE_LIMIT)
  {
    s_failures++;
    if (s_failures == BATTERY_FAILURE_LIMIT)
    {
      // 持续失效后清掉旧窗口，恢复采样时从新值建立平均值。
      s_window_count = 0U;
      s_window_sum = 0U;
      s_next_sample = 0U;
      taskENTER_CRITICAL();
      g_battery_available = 0U;
      taskEXIT_CRITICAL();
    }
  }
}

void app_battery_step(void)
{
  uint32_t now_ms = HAL_GetTick();
  bsp_power_battery_sample_t sample;
  uint16_t filtered_mv;
  uint8_t percent;

  if ((s_polled != 0U) && ((now_ms - s_last_poll_ms) < BATTERY_INTERVAL_MS))
  {
    return;
  }
  s_polled = 1U;
  s_last_poll_ms = now_ms;
  if (bsp_power_read_battery(&sample) == 0U)
  {
    record_failure();
    return;
  }

  g_battery_adc_raw = sample.adc_counts;
  if ((sample.millivolts < BATTERY_MIN_READING_MV) ||
      (sample.millivolts > BATTERY_MAX_READING_MV))
  {
    record_failure();
    return;
  }
  s_failures = 0U;

  if (s_window_count == BATTERY_WINDOW_SIZE)
  {
    s_window_sum -= s_window[s_next_sample];
  }
  else
  {
    s_window_count++;
  }
  s_window[s_next_sample] = sample.millivolts;
  s_window_sum += sample.millivolts;
  s_next_sample = (uint8_t)((s_next_sample + 1U) % BATTERY_WINDOW_SIZE);
  filtered_mv = (uint16_t)((s_window_sum + s_window_count / 2U) / s_window_count);
  percent = estimate_percent(filtered_mv);

  // 只在发布快照时进入临界区，ADC 等待和滤波在临界区外。
  taskENTER_CRITICAL();
  g_battery_mv = filtered_mv;
  g_battery_percent = percent;
  g_battery_sample_count++;
  g_battery_available = 1U;
  taskEXIT_CRITICAL();
}

uint8_t app_battery_get_sample(uint8_t *percent, uint16_t *millivolts)
{
  uint8_t available;

  if (percent == NULL)
  {
    return 0U;
  }

  taskENTER_CRITICAL();
  available = (uint8_t)g_battery_available;
  if (available != 0U)
  {
    *percent = (uint8_t)g_battery_percent;
    if (millivolts != NULL)
    {
      *millivolts = (uint16_t)g_battery_mv;
    }
  }
  taskEXIT_CRITICAL();
  return available;
}

uint8_t app_battery_get_percent(uint8_t *percent)
{
  return app_battery_get_sample(percent, NULL);
}
