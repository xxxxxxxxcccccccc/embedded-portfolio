/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_optical_gate.h"
#include <stddef.h>
#include "app_pulse.h"
#include <stdlib.h>

#define OPTICAL_GATE_CONTACT_MIN_COUNTS 5000U // 取自本板空置和手指贴合的试验范围。
#define OPTICAL_GATE_RAW_JUMP_COUNTS 2500U // 用离线波形选出的单帧跳变试验值。
#define OPTICAL_GATE_MOTION_COUNTS 600U // 三轴绝对差之和，待实板测量调整。
#define OPTICAL_GATE_STABLE_MS 1000U

volatile uint32_t g_optical_gate_state;
volatile uint8_t g_optical_bpm;
volatile uint32_t g_optical_gate_motion_counts;
volatile uint32_t g_optical_gate_raw_delta_counts;
volatile uint32_t g_optical_gate_stable_ms;
volatile uint32_t g_optical_gate_motion_blocks;
volatile uint32_t g_optical_gate_light_blocks;
volatile uint32_t g_optical_gate_opt_errors;
volatile uint32_t g_optical_gate_acc_errors;
volatile uint32_t g_optical_gate_gap_resets;

// 只有传感器任务读写历史样本，Watch 只读上面的观察量。
static bsp_mpu6050_accel_t s_last_accel;
static uint16_t s_last_raw;
static uint32_t s_last_sample_ms;
static uint32_t s_stable_ms;
static uint8_t s_have_sample;
static uint8_t s_stability_active;

void app_optical_gate_reset(void)
{
  s_have_sample = 0U;
  s_stability_active = 0U;
  s_stable_ms = 0U;
  g_optical_gate_stable_ms = 0U;
  g_optical_bpm = 0U;
  g_optical_gate_state = APP_OPTICAL_GATE_WAIT_SAMPLE;
  app_pulse_reset();
}

void app_optical_gate_step(uint32_t now_ms, const uint16_t *raw,
                           const bsp_mpu6050_accel_t *accel)
{
  uint32_t motion_counts = 0U;
  uint32_t raw_delta_counts = 0U;
  uint32_t sample_gap_ms = now_ms - s_last_sample_ms;
  uint8_t gap_reset = 0U;
  app_optical_gate_state_t state;

  if ((raw == NULL) || (accel == NULL))
  {
    app_pulse_diag_reason_t err_reason = raw == NULL ? APP_PULSE_DIAG_OPT_READ_ERR
                                                     : APP_PULSE_DIAG_ACC_READ_ERR;
    if (raw == NULL) g_optical_gate_opt_errors++;
    if (accel == NULL) g_optical_gate_acc_errors++;
    // 超过样本间隔上限后清空上下文，防止长缺口被识别为一个周期。
    g_optical_bpm = 0U;
    if (s_have_sample && sample_gap_ms <= APP_PULSE_MAX_GAP_MS)
    {
      // 单次读错立即隐藏结果，短暂缺样不向滤波器补造新值。
      app_pulse_diag_note_event(now_ms, err_reason);
      g_optical_gate_state = APP_OPTICAL_GATE_WAIT_SAMPLE;
      return;
    }
    if (s_have_sample != 0U) g_optical_gate_gap_resets++;
    app_pulse_reset();
    app_pulse_diag_note_event(now_ms, err_reason);
    s_have_sample = 0U;
    s_stability_active = 0U;
    s_stable_ms = 0U;
    g_optical_gate_motion_counts = 0U;
    g_optical_gate_raw_delta_counts = 0U;
    g_optical_gate_stable_ms = 0U;
    g_optical_gate_state = APP_OPTICAL_GATE_WAIT_SAMPLE;
    return;
  }

  if ((s_have_sample != 0U) &&
      (sample_gap_ms <= APP_PULSE_MAX_GAP_MS))
  {
    motion_counts = (uint32_t)(abs((int)accel->x - s_last_accel.x) +
                               abs((int)accel->y - s_last_accel.y) +
                               abs((int)accel->z - s_last_accel.z));
    raw_delta_counts = (uint32_t)abs((int)*raw - s_last_raw);
  }
  else
  {
    if (s_have_sample != 0U)
    {
      g_optical_gate_gap_resets++;
      gap_reset = 1U;
    }
    app_pulse_reset();
    s_stability_active = 0U;
    s_stable_ms = 0U;
  }
  s_last_accel = *accel;
  s_last_raw = *raw;
  s_last_sample_ms = now_ms;
  s_have_sample = 1U;

  g_optical_gate_motion_counts = motion_counts;
  g_optical_gate_raw_delta_counts = raw_delta_counts;

  if (*raw < OPTICAL_GATE_CONTACT_MIN_COUNTS)
  {
    state = APP_OPTICAL_GATE_NO_CONTACT;
  }
  else if (motion_counts >= OPTICAL_GATE_MOTION_COUNTS)
  {
    state = APP_OPTICAL_GATE_MOVING;
    g_optical_gate_motion_blocks++;
  }
  else if (raw_delta_counts >= OPTICAL_GATE_RAW_JUMP_COUNTS)
  {
    state = APP_OPTICAL_GATE_LIGHT_UNSTABLE;
    g_optical_gate_light_blocks++;
  }
  else
  {
    // 只累计两个合格采样间的时间，长间隔和失败都会重新计稳。
    s_stable_ms = s_stability_active ? s_stable_ms + sample_gap_ms : 0U;
    if (s_stable_ms >= OPTICAL_GATE_STABLE_MS)
    {
      s_stable_ms = OPTICAL_GATE_STABLE_MS;
    }
    s_stability_active = 1U;
    g_optical_gate_stable_ms = s_stable_ms;
    g_optical_gate_state = (s_stable_ms == OPTICAL_GATE_STABLE_MS)
                           ? APP_OPTICAL_GATE_READY : APP_OPTICAL_GATE_SETTLING;
    if (s_stable_ms == OPTICAL_GATE_STABLE_MS)
    {
      g_optical_bpm = app_pulse_sample(now_ms, *raw);
    }
    else
    {
      g_optical_bpm = 0U;
      if (gap_reset != 0U) app_pulse_diag_note_event(now_ms, APP_PULSE_DIAG_GAP_RESET);
      else app_pulse_diag_note_settling(now_ms);
    }
    return;
  }

  app_pulse_reset();
  app_pulse_diag_note_event(now_ms, APP_PULSE_DIAG_GATE_RESET);
  g_optical_bpm = 0U;
  s_stability_active = 0U;
  s_stable_ms = 0U;
  g_optical_gate_stable_ms = 0U;
  g_optical_gate_state = state;
}
