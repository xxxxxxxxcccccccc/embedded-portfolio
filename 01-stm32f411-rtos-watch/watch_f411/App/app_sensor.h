/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_SENSOR_H
#define WATCH_APP_SENSOR_H

#include <stdint.h>
#include "cmsis_os2.h"

typedef enum
{
  APP_EM7028_STARTING,
  APP_EM7028_SAMPLING,
  APP_EM7028_TASK_ERROR,
  APP_EM7028_PROBE_ERROR,
  APP_EM7028_CONFIG_ERROR,
  APP_EM7028_IDLE
} app_em7028_status_t;

extern volatile uint32_t g_em7028_sample_status;
extern volatile uint32_t g_em7028_raw;
extern volatile uint32_t g_em7028_sample_count;
extern volatile uint32_t g_em7028_sample_errors;
extern volatile uint32_t g_em7028_stack_min_bytes;
extern volatile uint32_t g_step_count;

// 读取表盘步数，FIFO 初始化成功时整次启动都使用 FIFO 的累计值。
uint8_t app_sensor_get_step_count(uint32_t *count);
// 光学值和运动量取自同一轮直读，过期或停靠时门控回到等待状态。
typedef struct
{
  uint32_t tick;
  uint32_t motion;
  uint16_t raw;
  uint8_t gate;
  uint8_t bpm;
} app_optical_sample_t;
void app_sensor_optical(app_optical_sample_t *sample);
// 传感器任务发布的只读周期诊断快照，GUI 拷贝后再格式化，不改变原估算路径。
typedef struct
{
  uint32_t tick;
  uint16_t seq;
  uint16_t ac_p2p;
  uint16_t ac_rms_x10;
  uint16_t score_x1000;
  uint16_t opt_errors;
  uint16_t acc_errors;
  uint16_t gap_resets;
  uint16_t stale_reads;
  uint8_t reason;
  uint8_t points;
  uint8_t cross_bpm;
  uint8_t win_bpm;
  uint8_t corr_bpm;
  uint8_t out_bpm;
} app_optical_diag_t;
void app_sensor_optical_diag(app_optical_diag_t *diag);
// GUI 只提交需求，所有开关与读写均由传感器任务完成。
void app_sensor_request_optical(uint8_t enabled);
// GUI 读取同一帧，单位为 0.1 °C 和 0.1 %RH，返回 0 时输出保持原值。
uint8_t app_sensor_get_temperature_humidity(int16_t *temperature_x10, uint16_t *humidity_x10);
// GUI 读取有效气压，单位为 Pa，返回 0 时保留调用方原值。
uint8_t app_sensor_get_pressure(uint32_t *pressure_pa);
// GUI 息屏前检查 FIFO；掉线时可保留运行态直读唤醒。
uint8_t app_sensor_fifo_wrist_available(void);

// 由 CubeMX 的传感器任务入口调用，独占共享软件 I²C。向 gui_thread 发送抬腕事件。
void app_sensor_run(osThreadId_t gui_thread);

#endif
