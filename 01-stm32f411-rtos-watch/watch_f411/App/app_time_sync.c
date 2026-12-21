#include "app_time_sync.h"
#include "app_clock.h"
#include "app_lvgl.h"
#include "bsp_clock.h"
#include "uart_app.h"
#include "usart.h"
#include "watch_ui.h"
#include <string.h>
#include "app_task_monitor.h"
#include "app_sensor.h"
#include "app_daily.h"
#include "FreeRTOS.h"
#include "task.h"
#include "lvgl.h"

#define LINE_TIMEOUT_MS 1500U

// 时间帧固定为 time,YYYY,MM,DD,hh,mm,ss。行分隔符不占正文空间。
static char s_line[sizeof("time,2000,01,01,00,00,00")];
static uint8_t s_used;
static uint8_t s_discard;
static uint32_t s_last_ms;

void app_time_sync_reset(void)
{
  s_used = 0U;
  s_discard = 0U;
}

static uint8_t pair_at(uint8_t i)
{
  return (uint8_t)((s_line[i] - '0') * 10 + (s_line[i + 1U] - '0'));
}

static uint8_t decode(bsp_clock_time_t *value)
{
  uint8_t i;

  if (s_used != sizeof(s_line) - 1U || memcmp(s_line, "time,20", 7U) != 0) return 0U;
  for (i = 7U; i < s_used; i++)
  {
    if (i % 3U == 0U)
    {
      if (s_line[i] != ',') return 0U;
    }
    else if (s_line[i] < '0' || s_line[i] > '9') return 0U;
  }
  value->year = pair_at(7U);
  value->month = pair_at(10U);
  value->day = pair_at(13U);
  value->hour = pair_at(16U);
  value->minute = pair_at(19U);
  value->second = pair_at(22U);
  return bsp_clock_valid(value);
}

static void handle_line(void)
{
  bsp_clock_time_t request = {0};
  bsp_clock_time_t actual;
  uint8_t query = s_discard == 0U && s_used == 5U && memcmp(s_line, "time?", 5U) == 0;

  if (!s_discard && s_used == 4U && memcmp(s_line, "opt?", 4U) == 0)
  {
    app_optical_sample_t optical;
    app_sensor_optical(&optical);
    app_lvgl_note_activity();
    my_printf(&huart1, "opt %lu %u %lu %u %u\r\n",
              (unsigned long)optical.tick, (unsigned)optical.raw, (unsigned long)optical.motion,
              (unsigned)optical.gate, (unsigned)optical.bpm);
    return;
  }
  // 独立只读诊断查询，单行最坏 88 字节，低于 my_printf 的 96 字节缓冲上限。
  if (!s_discard && s_used == 5U && memcmp(s_line, "optd?", 5U) == 0)
  {
    app_optical_diag_t diag;
    app_sensor_optical_diag(&diag);
    app_lvgl_note_activity();
    my_printf(&huart1, "optd %u %lu %u %u %u %u %u %u %u %u %u %u %u %u %u\r\n",
              (unsigned)diag.seq, (unsigned long)diag.tick, (unsigned)diag.reason,
              (unsigned)diag.points, (unsigned)diag.ac_p2p, (unsigned)diag.ac_rms_x10,
              (unsigned)diag.score_x1000, (unsigned)diag.cross_bpm, (unsigned)diag.win_bpm,
              (unsigned)diag.corr_bpm, (unsigned)diag.out_bpm, (unsigned)diag.opt_errors,
              (unsigned)diag.acc_errors, (unsigned)diag.gap_resets, (unsigned)diag.stale_reads);
    return;
  }
  // 仅在蓝牙页的串口窗口响应，栈水位和两个堆均以字节报告。
  if (!s_discard && s_used == 6U && memcmp(s_line, "stats?", 6U) == 0)
  {
    lv_mem_monitor_t mem;
    lv_mem_monitor(&mem);
    app_lvgl_note_activity();
    my_printf(&huart1, "stats %lu %lu %lu %lu %lu %lu %lu %lu\r\n",
              (unsigned long)g_gui_stack_min_bytes, (unsigned long)g_heartbeat_stack_min_bytes,
              (unsigned long)g_em7028_stack_min_bytes, (unsigned long)xPortGetFreeHeapSize(),
              (unsigned long)xPortGetMinimumEverFreeHeapSize(), (unsigned long)mem.free_size,
              (unsigned long)mem.free_biggest_size, (unsigned long)app_daily_save_errors());
    return;
  }
  if (!query && (s_discard || !decode(&request)))
  {
    my_printf(&huart1, "time error format\r\n");
    watch_ui_time_sync_result(0U);
    return;
  }
  if (query ? !bsp_clock_read(&actual) : !bsp_clock_set(&request, &actual))
  {
    my_printf(&huart1, "time error rtc\r\n");
    watch_ui_time_sync_result(0U);
    return;
  }
  if (!query)
  {
    app_clock_request_refresh();
    watch_ui_time_sync_result(1U);
  }
  app_lvgl_note_activity();
  my_printf(&huart1, "time %s 20%02u-%02u-%02u %02u:%02u:%02u %u\r\n",
            query ? "now" : "ok", (unsigned)actual.year, (unsigned)actual.month,
            (unsigned)actual.day, (unsigned)actual.hour, (unsigned)actual.minute,
            (unsigned)actual.second, (unsigned)actual.weekday);
}

void app_time_sync_feed(const uint8_t *data, uint16_t length, uint32_t now_ms)
{
  uint16_t i;

  // 跨 DMA 回调保留半行。超时及坏帧一直丢弃到下一分隔符，尾部不能另作命令。
  if (s_used != 0U && now_ms - s_last_ms >= LINE_TIMEOUT_MS) s_discard = 1U;
  s_last_ms = now_ms;
  for (i = 0U; i < length; i++)
  {
    uint8_t ch = data[i];

    if (ch == '\r' || ch == '\n')
    {
      if (s_used != 0U || s_discard != 0U) handle_line();
      app_time_sync_reset();
    }
    else if (ch < 32U || ch > 126U || s_used >= sizeof(s_line) - 1U)
    {
      s_discard = 1U;
    }
    else if (s_discard == 0U)
    {
      s_line[s_used++] = (char)ch;
    }
  }
}
