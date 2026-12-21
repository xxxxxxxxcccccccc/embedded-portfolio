/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_OPTICAL_GATE_H
#define WATCH_APP_OPTICAL_GATE_H

#include <stdint.h>
#include "bsp_mpu6050.h"

typedef enum
{
  APP_OPTICAL_GATE_WAIT_SAMPLE = 0,
  APP_OPTICAL_GATE_NO_CONTACT = 1,
  APP_OPTICAL_GATE_MOVING = 2,
  APP_OPTICAL_GATE_LIGHT_UNSTABLE = 3,
  APP_OPTICAL_GATE_SETTLING = 4,
  APP_OPTICAL_GATE_READY = 5
} app_optical_gate_state_t;

extern volatile uint32_t g_optical_gate_state;
extern volatile uint8_t g_optical_bpm;
extern volatile uint32_t g_optical_gate_motion_counts;
extern volatile uint32_t g_optical_gate_raw_delta_counts;
extern volatile uint32_t g_optical_gate_stable_ms;
extern volatile uint32_t g_optical_gate_motion_blocks;
extern volatile uint32_t g_optical_gate_light_blocks;
extern volatile uint32_t g_optical_gate_opt_errors;
extern volatile uint32_t g_optical_gate_acc_errors;
extern volatile uint32_t g_optical_gate_gap_resets;

// 只由传感器任务调用，NULL 表示本轮相应传感器没有有效读数。
void app_optical_gate_reset(void);
void app_optical_gate_step(uint32_t now_ms, const uint16_t *raw,
                           const bsp_mpu6050_accel_t *accel);

#endif
