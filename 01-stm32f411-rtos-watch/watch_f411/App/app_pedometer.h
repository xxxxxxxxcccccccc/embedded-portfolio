/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_PEDOMETER_H
#define WATCH_APP_PEDOMETER_H

#include <stdint.h>

// 每个采样来源各持有一份状态，开始使用前全部初始化为零。
typedef struct
{
  float smoothed_magnitude; // 快速平滑后的加速度大小，单位为原始计数。
  float baseline_magnitude; // 慢速跟随的基线，单位为原始计数。
  uint32_t last_sample_ms; // 最近有效样本的时间，单位为毫秒。
  uint32_t last_peak_ms; // 最近接受的候选峰时间，单位为毫秒。
  uint32_t step_count; // 已确认的累计步数。
  uint32_t candidate_count; // 已接受的候选峰总数。
  int32_t motion_counts; // 平滑后的大小减去基线，单位为原始计数。
  uint8_t has_sample; // 为 0 时，下一组有效样本重新建立基线和步频。
  uint8_t above_peak; // 已跨过高阈值，需降到低阈值才接收下一峰。
  uint8_t streak; // 当前连续合格的候选峰数，达到确认门槛后保持。
} app_pedometer_t;

// 输入为 ±8g 档原始计数和毫秒时间戳，state 由传感器任务独占。
void app_pedometer_step(app_pedometer_t *state, int16_t x, int16_t y, int16_t z, uint32_t now_ms);

// 样本中断时调用，下一帧重建基线，保留已累计的步数和候选峰。
void app_pedometer_reset_stream(app_pedometer_t *state);

#endif
