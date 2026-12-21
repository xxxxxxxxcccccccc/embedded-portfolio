/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_EM7028_CAPTURE_H
#define WATCH_APP_EM7028_CAPTURE_H

#include <stdint.h>

#define EM7028_CAPTURE_CAPACITY 512U
#define EM7028_CAPTURE_FORMAT_VERSION 1U

typedef enum
{
  EM7028_CAPTURE_IDLE = 0,
  EM7028_CAPTURE_RECORDING = 1,
  EM7028_CAPTURE_READY = 2,
  EM7028_CAPTURE_FULL = 3
} em7028_capture_status_t;

typedef struct
{
  uint16_t elapsed_ms; // 自本轮开始的实测时差，单位为毫秒。
  uint16_t raw_counts; // EM7028 有效原始值，单位为计数。
} em7028_capture_sample_t;

// 前 8 字节是导出头，后面是样本。格式由版本号区分。
typedef struct
{
  uint16_t format_version;
  uint16_t status;
  uint16_t sample_count;
  uint16_t read_errors;
  em7028_capture_sample_t samples[EM7028_CAPTURE_CAPACITY];
} em7028_capture_t;

extern volatile uint32_t g_em7028_capture_request;
extern volatile em7028_capture_t g_em7028_capture;

// 由传感器任务在每次采样结束后调用，失败时只记录丢样。
void app_em7028_capture_step(uint32_t now_ms, uint8_t sample_ok, uint16_t raw);

#endif
