/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_COMPASS_H
#define WATCH_APP_COMPASS_H

#include <stdint.h>

typedef enum
{
  APP_COMPASS_UNCALIBRATED,
  APP_COMPASS_WAIT_SAMPLE,
  APP_COMPASS_NEED_LEVEL,
  APP_COMPASS_CALIBRATING,
  APP_COMPASS_READY,
  APP_COMPASS_RETRY,
  APP_COMPASS_DISTURBED
} app_compass_status_t;

typedef enum
{
  APP_COMPASS_STORE_EMPTY,
  APP_COMPASS_STORE_LOADED,
  APP_COMPASS_STORE_SAVED,
  APP_COMPASS_STORE_READ_FAILED,
  APP_COMPASS_STORE_WRITE_FAILED
} app_compass_store_status_t;

extern volatile app_compass_store_status_t g_compass_store_status;

// GUI 任务独占航向、校准状态和 EEPROM。初始化在 GUI 启动时调用一次。
void app_compass_init(void);
void app_compass_start_calibration(uint32_t now_tick);
void app_compass_cancel_calibration(void);
// 只有返回 APP_COMPASS_READY 时，heading_deg 才是有效的 0 至 359 度磁航向。
app_compass_status_t app_compass_step(uint32_t now_tick, uint16_t *heading_deg);

#endif
