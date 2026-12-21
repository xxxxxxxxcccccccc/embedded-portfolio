#ifndef WATCH_APP_DAILY_H
#define WATCH_APP_DAILY_H

#include <stdint.h>

// 由 GUI 任务独占。日历和步数可以分别暂时失效。
void app_daily_init(void);
void app_daily_date(uint8_t year, uint8_t month, uint8_t day);
uint32_t app_daily_update(uint32_t total);
uint8_t app_daily_available(void);
uint32_t app_daily_day_key(void);
uint8_t app_daily_wrist(void);
uint8_t app_daily_quiet(void);
uint8_t app_daily_idle_seconds(void);
void app_daily_cycle_idle(void);
void app_daily_preferences(uint8_t wrist, uint8_t quiet);
uint32_t app_daily_save_errors(void);

#endif
