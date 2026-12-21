/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_em7028_capture.h"
#include <stddef.h>

#define EM7028_CAPTURE_DURATION_MS 10000U

// Keil 导出的内存会按固定布局解码，编译期检查字段对齐和总长度。
typedef char em7028_capture_layout_check[
    (offsetof(em7028_capture_t, samples) == 8U &&
     sizeof(em7028_capture_sample_t) == 4U &&
     sizeof(em7028_capture_t) == (8U + 4U * EM7028_CAPTURE_CAPACITY)) ? 1 : -1];

volatile uint32_t g_em7028_capture_request; // 在 Keil Watch 写 1 启动一轮。
volatile em7028_capture_t g_em7028_capture;

static uint32_t s_started_ms;

void app_em7028_capture_step(uint32_t now_ms, uint8_t sample_ok, uint16_t raw)
{
  uint32_t elapsed_ms;
  uint16_t index;

  if (g_em7028_capture_request != 0U)
  {
    g_em7028_capture_request = 0U;
    // 录制中的重复请求不打断当前波形。
    if (g_em7028_capture.status != EM7028_CAPTURE_RECORDING)
    {
      s_started_ms = now_ms;
      g_em7028_capture.format_version = EM7028_CAPTURE_FORMAT_VERSION;
      g_em7028_capture.sample_count = 0U;
      g_em7028_capture.read_errors = 0U;
      g_em7028_capture.status = EM7028_CAPTURE_RECORDING;
    }
  }

  if (g_em7028_capture.status != EM7028_CAPTURE_RECORDING)
  {
    return;
  }

  elapsed_ms = now_ms - s_started_ms;
  if (elapsed_ms >= EM7028_CAPTURE_DURATION_MS)
  {
    // 到时间就冻结快照，即使中间有丢样也能结束。
    g_em7028_capture.status = EM7028_CAPTURE_READY;
    return;
  }

  if (sample_ok == 0U)
  {
    g_em7028_capture.read_errors++;
    return;
  }

  index = g_em7028_capture.sample_count;
  g_em7028_capture.samples[index].elapsed_ms = (uint16_t)elapsed_ms;
  g_em7028_capture.samples[index].raw_counts = raw;
  g_em7028_capture.sample_count = index + 1U;

  if (g_em7028_capture.sample_count == EM7028_CAPTURE_CAPACITY)
  {
    // 先保存最后一个有效样本，再发布已满状态。
    g_em7028_capture.status = EM7028_CAPTURE_FULL;
  }
}
