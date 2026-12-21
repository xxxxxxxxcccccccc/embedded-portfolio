#include "app_power.h"
#include "app_wrist.h"
#include "bsp_clock.h"
#include "bsp_power.h"
#include "cmsis_os2.h"
#include "stm32f4xx_it.h"
#include "uart_app.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>

#define STOP_REQUEST          (1U << 0)
#define STOP_HEARTBEAT_READY  (1U << 1)
#define STOP_SENSOR_READY     (1U << 2)
#define STOP_RUN              (1U << 3)
#define STOP_FIFO_REQUEST     (1U << 4)
#define STOP_FIFO_DONE        (1U << 5)
#define STOP_CHECK_WRIST      (1U << 6)
#define STOP_FIFO_UNAVAILABLE (1U << 7)
#define STOP_ALL_READY        (STOP_HEARTBEAT_READY | STOP_SENSOR_READY)
#define STOP_READY_TIMEOUT_TICKS 1800U
#define STOP_FIFO_TIMEOUT_TICKS 250U

typedef enum
{
  STOP_CANCEL_NONE,
  STOP_CANCEL_NO_EVENTS,
  STOP_CANCEL_STALE_READY,
  STOP_CANCEL_READY_TIMEOUT,
  STOP_CANCEL_UART,
  STOP_CANCEL_EARLY_KEY2,
  STOP_CANCEL_WFI_RETURNED,
  STOP_CANCEL_OTHER_WAKE,
  STOP_CANCEL_RTC_START,
  STOP_CANCEL_FIFO_TIMEOUT,
  STOP_CANCEL_WRIST_FIFO
} stop_cancel_reason_t;

static osEventFlagsId_t s_stop_flags;
static volatile uint8_t s_sensor_offline;
static uint32_t s_stop_key2_edges;

volatile uint32_t g_stop_key2_wakes;
volatile uint32_t g_stop_rtc_wakes;
volatile uint32_t g_stop_wrist_wakes; // 进入 STOP 后，由 FIFO 抬腕事件结束休眠的次数。
volatile uint32_t g_stop_rtc_wakeup_errors;
volatile uint32_t g_stop_fifo_wait_errors;
volatile uint32_t g_stop_cancel_count;
volatile uint32_t g_stop_last_cancel_reason;
volatile uint32_t g_stop_last_ready_mask;
volatile uint32_t g_stop_rtc_sync_errors;

void app_power_init(void)
{
  s_stop_flags = osEventFlagsNew(NULL);
}

static void park_if_requested(uint32_t ready_bit)
{
  if ((s_stop_flags != NULL) && ((osEventFlagsGet(s_stop_flags) & STOP_REQUEST) != 0U))
  {
    // 报就绪以后不再访问外设，直到 GUI 发出恢复通知。
    (void)osEventFlagsSet(s_stop_flags, ready_bit);
    (void)osEventFlagsWait(s_stop_flags, STOP_RUN, osFlagsWaitAny | osFlagsNoClear, osWaitForever);
    (void)osEventFlagsClear(s_stop_flags, ready_bit);
  }
}

void app_power_heartbeat_checkpoint(void)
{
  park_if_requested(STOP_HEARTBEAT_READY);
}

uint8_t app_power_sensor_parking(void)
{
  return s_stop_flags != NULL && (osEventFlagsGet(s_stop_flags) & STOP_REQUEST) != 0U;
}

uint8_t app_power_fifo_should_continue(void)
{
  return ((osEventFlagsGet(s_stop_flags) & STOP_REQUEST) != 0U) &&
         (g_key2_exti_count == s_stop_key2_edges);
}

void app_power_sensor_checkpoint(app_power_fifo_service_t service_fifo, const void *context)
{
  if ((s_stop_flags == NULL) || ((osEventFlagsGet(s_stop_flags) & STOP_REQUEST) == 0U))
  {
    return;
  }

  (void)osEventFlagsSet(s_stop_flags, STOP_SENSOR_READY);
  for (;;)
  {
    uint32_t completion = STOP_FIFO_DONE;
    uint32_t flags = osEventFlagsWait(s_stop_flags, STOP_RUN | STOP_FIFO_REQUEST,
                                      osFlagsWaitAny | osFlagsNoClear, osWaitForever);

    if (((flags & (osFlagsError | STOP_RUN)) != 0U) ||
        ((osEventFlagsGet(s_stop_flags) & STOP_REQUEST) == 0U))
    {
      break;
    }
    (void)osEventFlagsClear(s_stop_flags, STOP_FIFO_REQUEST);
    if ((service_fifo != NULL) && (app_power_fifo_should_continue() != 0U))
    {
      uint8_t check_wrist = (flags & STOP_CHECK_WRIST) != 0U;

      if ((service_fifo(context, check_wrist) == 0U) && (check_wrist != 0U))
      {
        completion |= STOP_FIFO_UNAVAILABLE;
      }
    }
    // 归还总线后同时发布本轮完成和 FIFO 状态。
    (void)osEventFlagsSet(s_stop_flags, completion);
  }
  (void)osEventFlagsClear(s_stop_flags, STOP_SENSOR_READY);
}

void app_power_sensor_offline(void)
{
  // 传感器任务没有总线事务可等待，后续每轮都视为已就绪。
  s_sensor_offline = 1U;
  if (s_stop_flags != NULL)
  {
    (void)osEventFlagsSet(s_stop_flags, STOP_SENSOR_READY);
  }
}

static void record_cancel(stop_cancel_reason_t reason)
{
  g_stop_last_cancel_reason = reason;
  g_stop_cancel_count++;
}

static bsp_power_stop_result_t enter_stop(uint32_t starting_edges)
{
  bsp_power_stop_result_t result;

  vTaskSuspendAll();
  result = bsp_power_stop_once(starting_edges);
  (void)xTaskResumeAll();
  return result;
}

static bsp_power_stop_result_t wait_with_screen_off(uint32_t starting_edges, uint8_t check_wrist,
                                                    uint32_t baseline, stop_cancel_reason_t *reason,
                                                    app_power_tick_fn_t on_tick, uint8_t *focus_due)
{
  for (;;)
  {
    bsp_power_stop_result_t result = enter_stop(starting_edges);

    if (result == BSP_POWER_STOP_SKIPPED)
    {
      // 让入睡前碰到的挂起中断先处理完，后台任务仍停在就绪点。
      osDelay(1U);
      result = enter_stop(starting_edges);
    }
    if (result != BSP_POWER_STOP_WAKE_RTC)
    {
      return result;
    }
    g_stop_rtc_wakes++;
    if ((s_sensor_offline == 0U) && (app_power_fifo_should_continue() != 0U))
    {
      uint32_t flags;

      (void)osEventFlagsClear(s_stop_flags, STOP_FIFO_DONE | STOP_FIFO_UNAVAILABLE);
      (void)osEventFlagsSet(s_stop_flags, STOP_FIFO_REQUEST);
      flags = osEventFlagsWait(s_stop_flags, STOP_FIFO_DONE, osFlagsWaitAny, STOP_FIFO_TIMEOUT_TICKS);
      if ((flags & osFlagsError) != 0U)
      {
        // 超时后走统一恢复路径，可能仍在进行的事务结束前不得再次睡眠。
        g_stop_fifo_wait_errors++;
        *reason = STOP_CANCEL_FIFO_TIMEOUT;
        return BSP_POWER_STOP_SKIPPED;
      }
      if ((flags & STOP_FIFO_UNAVAILABLE) != 0U)
      {
        *reason = STOP_CANCEL_WRIST_FIFO;
        return BSP_POWER_STOP_SKIPPED;
      }
      if ((check_wrist != 0U) && (app_wrist_raise_count() != baseline) &&
          (app_power_fifo_should_continue() != 0U))
      {
        // 只有批读确认了新抬腕事件，这次 RTC 唤醒才结束黑屏循环。
        return BSP_POWER_STOP_WAKE_RTC;
      }
    }
    if (on_tick != NULL && app_power_fifo_should_continue() != 0U)
    {
      if (!bsp_clock_resync()) g_stop_rtc_sync_errors++;
      else if (on_tick())
      {
        *focus_due = 1U;
        return BSP_POWER_STOP_WAKE_RTC;
      }
    }
    // 自动重装定时器继续计时，保留最初的 KEY2 边沿基线。
  }
}

static uint32_t park_tasks(uint32_t starting_edges, uint8_t check_wrist)
{
  uint32_t previous_flags;
  uint32_t result_flags;

  g_stop_last_ready_mask = 0U;
  if (s_stop_flags == NULL)
  {
    record_cancel(STOP_CANCEL_NO_EVENTS);
    return 0U;
  }

  // 在线任务需撤回上一轮确认，离线传感器的确认位则一直有效。
  previous_flags = osEventFlagsGet(s_stop_flags);
  if ((previous_flags & (s_sensor_offline ? STOP_HEARTBEAT_READY : STOP_ALL_READY)) != 0U)
  {
    g_stop_last_ready_mask = previous_flags & STOP_ALL_READY;
    record_cancel(STOP_CANCEL_STALE_READY);
    return 0U;
  }

  s_stop_key2_edges = starting_edges;
  (void)osEventFlagsClear(s_stop_flags, STOP_RUN);
  (void)osEventFlagsSet(s_stop_flags, STOP_REQUEST | (check_wrist != 0U ? STOP_CHECK_WRIST : 0U));
  result_flags = osEventFlagsWait(s_stop_flags, STOP_ALL_READY,
                                  osFlagsWaitAll | osFlagsNoClear, STOP_READY_TIMEOUT_TICKS);
  g_stop_last_ready_mask = osEventFlagsGet(s_stop_flags) & STOP_ALL_READY;
  return result_flags;
}

static void resume_tasks(void)
{
  (void)osEventFlagsClear(s_stop_flags, STOP_REQUEST | STOP_FIFO_REQUEST | STOP_FIFO_DONE |
                         STOP_CHECK_WRIST | STOP_FIFO_UNAVAILABLE);
  (void)osEventFlagsSet(s_stop_flags, STOP_RUN);
}

void app_power_request_upgrade(void)
{
  uint32_t flags = park_tasks(g_key2_exti_count, 0U);

  if (flags == 0U) return;
  if ((flags & osFlagsError) == 0U && (flags & STOP_ALL_READY) == STOP_ALL_READY &&
      uart_rx_pause_for_stop() != 0U)
  {
    // 成功时不返回。写入失败必须恢复串口和任务，允许用户取消或重试。
    bsp_clock_request_upgrade();
    uart_rx_resume_from_stop();
  }
  resume_tasks();
}

app_power_wake_source_t app_power_wait_for_wake(uint8_t check_wrist, uint32_t baseline,
                                               app_power_tick_fn_t on_tick)
{
  uint8_t focus_due = 0U;
  uint32_t starting_edges = g_key2_exti_count;
  uint32_t result_flags;
  bsp_power_stop_result_t result = BSP_POWER_STOP_SKIPPED;
  stop_cancel_reason_t reason = STOP_CANCEL_NONE;
  uint8_t wrist_raised_before_stop = 0U;

  result_flags = park_tasks(starting_edges, check_wrist);
  if (result_flags == 0U) return APP_POWER_WAKE_NONE;
  if ((result_flags & osFlagsError) != 0U)
  {
    reason = STOP_CANCEL_READY_TIMEOUT;
  }
  else if ((check_wrist != 0U) && (app_wrist_raise_count() != baseline))
  {
    // 停靠期间传感器可能刚识别出动作，保留这次抬腕。
    wrist_raised_before_stop = 1U;
  }
  else if (uart_rx_pause_for_stop() == 0U)
  {
    reason = STOP_CANCEL_UART;
  }
  else
  {
    uint32_t rtc_wakes_before = g_stop_rtc_wakes;

    if (bsp_clock_wakeup_start_1s() != 0U)
    {
      result = wait_with_screen_off(starting_edges, check_wrist, baseline, &reason, on_tick, &focus_due);
    }
    else
    {
      reason = STOP_CANCEL_RTC_START;
      g_stop_rtc_wakeup_errors++;
    }
    if (bsp_clock_wakeup_stop() == 0U)
    {
      g_stop_rtc_wakeup_errors++;
    }
    uart_rx_resume_from_stop();

    if ((result == BSP_POWER_STOP_WAKE_KEY2) || (result == BSP_POWER_STOP_WAKE_OTHER) ||
        (g_stop_rtc_wakes != rtc_wakes_before))
    {
      if (bsp_clock_resync() == 0U)
      {
        g_stop_rtc_sync_errors++;
      }
    }
  }

  resume_tasks();

  if (result == BSP_POWER_STOP_WAKE_KEY2)
  {
    g_stop_last_cancel_reason = STOP_CANCEL_NONE;
    g_stop_key2_wakes++;
    return APP_POWER_WAKE_KEY2;
  }
  if (((result == BSP_POWER_STOP_WAKE_RTC) || (wrist_raised_before_stop != 0U)) &&
      (g_key2_exti_count == starting_edges))
  {
    g_stop_last_cancel_reason = STOP_CANCEL_NONE;
    if (focus_due) return APP_POWER_WAKE_FOCUS;
    if (result == BSP_POWER_STOP_WAKE_RTC)
    {
      g_stop_wrist_wakes++;
    }
    return APP_POWER_WAKE_WRIST;
  }
  if (reason == STOP_CANCEL_NONE)
  {
    if ((result == BSP_POWER_STOP_KEY2_BEFORE_SLEEP) || (g_key2_exti_count != starting_edges))
    {
      reason = STOP_CANCEL_EARLY_KEY2;
    }
    else if (result == BSP_POWER_STOP_WAKE_OTHER)
    {
      reason = STOP_CANCEL_OTHER_WAKE;
    }
    else
    {
      reason = STOP_CANCEL_WFI_RETURNED;
    }
  }
  record_cancel(reason);
  if ((result == BSP_POWER_STOP_KEY2_BEFORE_SLEEP) || (g_key2_exti_count != starting_edges))
  {
    return APP_POWER_WAKE_KEY2;
  }
  return APP_POWER_WAKE_NONE;
}
