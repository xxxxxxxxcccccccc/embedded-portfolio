#include"app_clock.h"
#include <stdint.h>
#include "main.h"
#include "bsp_clock.h"
#include "watch_ui.h"
#include "app_daily.h"

#define APP_CLOCK_POLL_MS 200U

volatile uint32_t g_rtc_read_count;//成功读取日历的次数，次
volatile uint32_t g_rtc_errors;//读取失败累计次数，次
volatile uint32_t g_rtc_hour;//最近有效小时，小时
volatile uint32_t g_rtc_minute;//最近有效分钟，分钟
volatile uint32_t g_rtc_second;//最近有效秒数，秒
volatile uint32_t g_rtc_ui_errors; // 有效RTC时间被UI接口拒绝的累计次数

static uint32_t s_last_poll_ms;//上次采样时间

void app_clock_init(void)
{
	  g_rtc_read_count=0;
	  g_rtc_errors=0;
	  g_rtc_hour=0;
	  g_rtc_minute=0;
	  g_rtc_second=0;
	  g_rtc_ui_errors=0;
	  s_last_poll_ms = HAL_GetTick();
}



void app_clock_request_refresh(void)
{
  // GUI 首帧需要 RTC 新快照，保留既有计数和采样流程。
  s_last_poll_ms = HAL_GetTick() - APP_CLOCK_POLL_MS;
}

void app_clock_step(void)
{
	uint32_t s_poll_ms = HAL_GetTick();
	if(s_poll_ms - s_last_poll_ms < APP_CLOCK_POLL_MS) // 200ms周期
	{
		return;
	}
	else
	{
	s_last_poll_ms = s_poll_ms;	
	bsp_clock_time_t snapshot;
	uint8_t read_ok;
	read_ok = bsp_clock_read(&snapshot);
	if(read_ok)
	{
		g_rtc_read_count+=1;
		g_rtc_hour=snapshot.hour;
		g_rtc_minute=snapshot.minute;
		g_rtc_second=snapshot.second;
		uint8_t ui_ok = watch_ui_set_clock(snapshot.hour, snapshot.minute, snapshot.second);
		app_daily_date(snapshot.year, snapshot.month, snapshot.day);
		watch_ui_set_date(snapshot.month, snapshot.day, snapshot.weekday);
		if(!ui_ok)
		{
			g_rtc_ui_errors+=1;
		}
	}
	else
	{
		g_rtc_errors+=1;

		watch_ui_clock_error();
	}
		
	}

}


uint8_t app_clock_read_ms(uint32_t *value)
{
  static const uint16_t days_before_month[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  bsp_clock_time_t time;
  uint32_t days;

  if (value == NULL || bsp_clock_read(&time) == 0U)
  {
    return 0U;
  }
  app_daily_date(time.year, time.month, time.day);
  // RTC 使用 2000 至 2099 年。闰年表按每四年重复，每次乘法允许 uint32_t 回绕。
  days = (uint32_t)time.year * 365U + ((uint32_t)time.year + 3U) / 4U;
  days += days_before_month[time.month - 1U] + (uint32_t)time.day - 1U;
  if (time.month > 2U && time.year % 4U == 0U)
  {
    days++;
  }
  *value = (((days * 24U + time.hour) * 60U + time.minute) * 60U + time.second) * 1000U +
           time.millisecond;
  return 1U;
}
