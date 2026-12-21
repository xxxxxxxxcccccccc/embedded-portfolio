#include "bsp_clock.h" // 核对接口与日历类型
#include "rtc.h" // 使用CubeMX生成的唯一RTC句柄和HAL接口
#include <stddef.h> // 使用NULL
#include "../../boot_request.h"
#define RTC_WAKEUP_RELOAD_1S 2047U

volatile uint32_t g_rtc_wakeup_irq_count;

uint32_t bsp_clock_daily_read(uint8_t index)
{
  if (index >= 8U) return 0U;
  return HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR3 + index);
}

uint8_t bsp_clock_daily_write(uint8_t index, uint32_t word)
{
  if (index >= 8U) return 0U;
  HAL_PWR_EnableBkUpAccess();
  HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR3 + index, word);
  return bsp_clock_daily_read(index) == word;
}

void bsp_clock_request_upgrade(void)
{
#if defined(WATCH_APP_VTOR) && (WATCH_APP_VTOR == 0x0800C000U)
  HAL_PWR_EnableBkUpAccess();
  HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR2, WATCH_BOOT_REQUEST_MAGIC);
  if (HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR2) == WATCH_BOOT_REQUEST_MAGIC)
  {
    NVIC_SystemReset();
  }
  HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR2, 0U);
#endif
}

static void clear_wakeup_pending(void)
{
  __HAL_RTC_WAKEUPTIMER_CLEAR_FLAG(&hrtc, RTC_FLAG_WUTF);
  __HAL_RTC_WAKEUPTIMER_EXTI_CLEAR_FLAG();
  HAL_NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
}

uint8_t bsp_clock_wakeup_stop(void)
{
  HAL_StatusTypeDef status;

  HAL_PWR_EnableBkUpAccess();
  HAL_NVIC_DisableIRQ(RTC_WKUP_IRQn);
  status = HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
  // 当前 HAL 的停表接口不清 WUTF 和 EXTI 挂起位。
  clear_wakeup_pending();
  __HAL_RTC_WAKEUPTIMER_EXTI_DISABLE_IT();
  return status == HAL_OK ? 1U : 0U;
}

uint8_t bsp_clock_wakeup_start_1s(void)
{
  HAL_PWR_EnableBkUpAccess();
  HAL_NVIC_DisableIRQ(RTC_WKUP_IRQn);
  clear_wakeup_pending();
  // LSE 除以 16 后每秒 2048 拍，重装值包含计数到零的一拍。
  if (HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, RTC_WAKEUP_RELOAD_1S,
                                  RTC_WAKEUPCLOCK_RTCCLK_DIV16) != HAL_OK)
  {
    return 0U;
  }
  HAL_NVIC_EnableIRQ(RTC_WKUP_IRQn);
  return 1U;
}

void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *rtc_handle)
{
  if (rtc_handle->Instance == RTC)
  {
    g_rtc_wakeup_irq_count++;
  }
}

uint8_t bsp_clock_resync(void)
{
  return HAL_RTC_WaitForSynchro(&hrtc) == HAL_OK;
}

uint32_t bsp_clock_marker(void) // GUI线程只读，不在运行期重设备份域
{ // 备份标记读取开始
  return HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR1); // 本实验只占用DR1
} // 备份标记读取结束
static uint8_t month_length(uint8_t year, uint8_t month)
{
  static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

  // RTC 的年份范围限定在 2000 至 2099 年。
  return (month == 2U && year % 4U == 0U) ? 29U : days[month - 1U];
}

uint8_t bsp_clock_valid(const bsp_clock_time_t *value)
{
  return value != NULL && value->year <= 99U && value->month >= 1U && value->month <= 12U &&
         value->day >= 1U && value->day <= month_length(value->year, value->month) &&
         value->hour < 24U && value->minute < 60U && value->second < 60U;
}

uint8_t bsp_clock_set(const bsp_clock_time_t *value, bsp_clock_time_t *verified)
{
  uint32_t days;
  uint32_t tr;
  uint32_t dr;
  uint8_t month;
  uint8_t weekday;
  HAL_StatusTypeDef status;

  if (!bsp_clock_valid(value) || verified == NULL || verified == value) return 0U;
  // 2000 年元旦为周六，RTC 规定周一为 1。
  days = 365U * value->year + (value->year + 3U) / 4U + value->day - 1U;
  for (month = 1U; month < value->month; month++)
  {
    days += month_length(value->year, month);
  }
  weekday = (uint8_t)((days + 5U) % 7U + 1U);
  tr = ((uint32_t)RTC_ByteToBcd2(value->hour) << RTC_TR_HU_Pos) |
       ((uint32_t)RTC_ByteToBcd2(value->minute) << RTC_TR_MNU_Pos) |
       RTC_ByteToBcd2(value->second);
  dr = ((uint32_t)RTC_ByteToBcd2(value->year) << RTC_DR_YU_Pos) |
       ((uint32_t)RTC_ByteToBcd2(value->month) << RTC_DR_MU_Pos) |
       ((uint32_t)weekday << RTC_DR_WDU_Pos) | RTC_ByteToBcd2(value->day);

  // 单次初始化窗口同时提交日期和时间，避免跨午夜或第二次进入失败时只写了一半。
  HAL_PWR_EnableBkUpAccess();
  __HAL_RTC_WRITEPROTECTION_DISABLE(&hrtc);
  status = RTC_EnterInitMode(&hrtc);
  if (status == HAL_OK)
  {
    hrtc.Instance->TR = tr & RTC_TR_RESERVED_MASK;
    hrtc.Instance->DR = dr & RTC_DR_RESERVED_MASK;
    status = RTC_ExitInitMode(&hrtc);
  }
  else
  {
    CLEAR_BIT(hrtc.Instance->ISR, RTC_ISR_INIT);
  }
  __HAL_RTC_WRITEPROTECTION_ENABLE(&hrtc);
  if (status != HAL_OK || !bsp_clock_read(verified)) return 0U;
  return verified->year == value->year && verified->month == value->month &&
         verified->day == value->day && verified->weekday == weekday &&
         verified->hour == value->hour && verified->minute == value->minute &&
         verified->second == value->second;
}

uint8_t bsp_clock_read(bsp_clock_time_t *value) // 只由GUI线程调用，初始化已由main完成
{ // 日历读取开始
  RTC_TimeTypeDef time = {0}; // 本次时间快照
  RTC_DateTypeDef date = {0}; // 本次日期快照
  HAL_StatusTypeDef time_status; // 时间读取结果
  HAL_StatusTypeDef date_status; // 日期读取结果
  bsp_clock_time_t snapshot = {0};
  if (value == NULL) return 0U; // 不解引用空输出
  time_status = HAL_RTC_GetTime(&hrtc, &time, RTC_FORMAT_BIN); // 先读取时间，会锁住高阶影子寄存器
  date_status = HAL_RTC_GetDate(&hrtc, &date, RTC_FORMAT_BIN); // 即使界面不显示日期也必须读取，解锁下一次快照
  if ((time_status != HAL_OK) || (date_status != HAL_OK)) return 0U; // 读取不完整不提交输出
  snapshot.year = date.Year; // 提交年份后两位
  snapshot.month = date.Month; // 提交月份
  snapshot.day = date.Date; // 提交当月日期
  snapshot.hour = time.Hours; // BIN模式得到普通二进制数，不是BCD编码
  snapshot.minute = time.Minutes; // 提交分钟
  snapshot.second = time.Seconds; // 提交秒数
  snapshot.millisecond = time.SubSeconds <= time.SecondFraction ?
      (uint16_t)((time.SecondFraction - time.SubSeconds) * 1000U / (time.SecondFraction + 1U)) : 0U;
  snapshot.weekday = date.WeekDay; // 由显示层校验并显示星期。
  if (!bsp_clock_valid(&snapshot)) return 0U;
  *value = snapshot;
  return 1U; // 输出为完整有效快照
} // 日历读取结束
