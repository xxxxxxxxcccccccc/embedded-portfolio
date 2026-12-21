/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_WDOG_TEST_H
#define WATCH_APP_WDOG_TEST_H

#include <stdint.h>

typedef enum
{
  APP_WDOG_TEST_IDLE,
  APP_WDOG_TEST_FEEDING,
  APP_WDOG_TEST_WAIT_RESET,
  APP_WDOG_TEST_FEED_COMPLETE,
  APP_WDOG_TEST_RESET_TIMEOUT,
  APP_WDOG_TEST_CANCELLED
} app_wdog_test_state_t;

// Keil Watch 写入一次请求。1 连续喂狗，2 喂狗后冻结 WDI。
extern volatile uint32_t g_wdog_test_request;
extern volatile app_wdog_test_state_t g_wdog_test_state;
extern volatile uint32_t g_wdog_wdi_edges;
extern volatile uint32_t g_wdog_reset_flags;

void app_wdog_test_capture_reset(void);
// 仅亮屏 GUI 调用。返回 1 时已启动一轮试验。
uint8_t app_wdog_test_step(uint32_t now_ms);
void app_wdog_test_cancel(void);

#endif
