/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_pedometer.h"
#include <math.h>

#define STEP_PEAK_COUNTS 350.0f
#define STEP_RELEASE_COUNTS 120.0f
#define STEP_MIN_INTERVAL_MS 250U
#define STEP_MAX_INTERVAL_MS 1500U
#define STEP_MAX_SAMPLE_GAP_MS 250U
#define STEP_CONFIRM_PEAKS 3U

static void accept_step_candidate(app_pedometer_t *state, uint32_t now_ms)
{
  uint32_t interval_ms = now_ms - state->last_peak_ms;

  if ((state->streak == 0U) || (interval_ms > STEP_MAX_INTERVAL_MS))
  {
    state->streak = 1U;
  }
  else if (interval_ms < STEP_MIN_INTERVAL_MS)
  {
    return;
  }
  else if (state->streak == STEP_CONFIRM_PEAKS)
  {
    state->step_count++;
  }
  else
  {
    state->streak++;
    if (state->streak == STEP_CONFIRM_PEAKS)
    {
      // 步频确认后，将这一组连续的起始步一起记入。
      state->step_count += STEP_CONFIRM_PEAKS;
    }
  }

  state->last_peak_ms = now_ms;
  state->candidate_count++;
}

void app_pedometer_reset_stream(app_pedometer_t *state)
{
  state->has_sample = 0U;
  state->motion_counts = 0;
}

void app_pedometer_step(app_pedometer_t *state, int16_t x, int16_t y, int16_t z, uint32_t now_ms)
{
  float ax = (float)x;
  float ay = (float)y;
  float az = (float)z;
  float magnitude = sqrtf(ax * ax + ay * ay + az * az);
  float motion;

  if (magnitude == 0.0f)
  {
    return;
  }

  if ((state->has_sample == 0U) || ((now_ms - state->last_sample_ms) > STEP_MAX_SAMPLE_GAP_MS))
  {
    // 首次采样或采样中断后从当前位置建基线，避免把跳变算成一步。
    state->smoothed_magnitude = magnitude;
    state->baseline_magnitude = magnitude;
    state->last_sample_ms = now_ms;
    state->has_sample = 1U;
    state->above_peak = 0U;
    state->streak = 0U;
    state->motion_counts = 0;
    return;
  }

  state->last_sample_ms = now_ms;
  state->smoothed_magnitude += 0.30f * (magnitude - state->smoothed_magnitude);
  state->baseline_magnitude += 0.04f * (state->smoothed_magnitude - state->baseline_magnitude);
  motion = state->smoothed_magnitude - state->baseline_magnitude;
  state->motion_counts = (int32_t)motion;

  // 等信号降到较低阈值后再找下一峰，同一峰跨多个采样不会重复计步。
  if (motion <= STEP_RELEASE_COUNTS)
  {
    state->above_peak = 0U;
  }
  else if ((state->above_peak == 0U) && (motion >= STEP_PEAK_COUNTS))
  {
    state->above_peak = 1U;
    accept_step_candidate(state, now_ms);
  }
}
