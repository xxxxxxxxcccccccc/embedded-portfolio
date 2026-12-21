/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_wdog_test.h"
#include "bsp_wdog.h"

#define WDOG_TEST_FEED_ONLY 1U
#define WDOG_TEST_STOP_FEED 2U
#define WDOG_WDI_TOGGLE_MS 200U
#define WDOG_FEED_TEST_MS 10000U
#define WDOG_BEFORE_STOP_MS 5000U
#define WDOG_WAIT_RESET_MS 3500U

volatile uint32_t g_wdog_test_request;
volatile app_wdog_test_state_t g_wdog_test_state;
volatile uint32_t g_wdog_wdi_edges;
volatile uint32_t g_wdog_reset_flags;

static uint32_t s_mode;
static uint32_t s_phase_started_ms;
static uint32_t s_last_edge_ms;

void app_wdog_test_capture_reset(void)
{
  g_wdog_reset_flags = bsp_wdog_take_reset_flags();
}

static void finish_test(app_wdog_test_state_t result)
{
  bsp_wdog_bypass();
  g_wdog_test_state = result;
}

uint8_t app_wdog_test_step(uint32_t now_ms)
{
  uint32_t request = g_wdog_test_request;

  if (request != 0U)
  {
    g_wdog_test_request = 0U;
  }

  if (g_wdog_test_state == APP_WDOG_TEST_FEEDING)
  {
    uint32_t elapsed = now_ms - s_phase_started_ms;

    if ((s_mode == WDOG_TEST_FEED_ONLY) && (elapsed >= WDOG_FEED_TEST_MS))
    {
      finish_test(APP_WDOG_TEST_FEED_COMPLETE);
    }
    else if ((s_mode == WDOG_TEST_STOP_FEED) && (elapsed >= WDOG_BEFORE_STOP_MS))
    {
      // WDI 悬空会关闭超时检测，停喂时保持当前输出电平。
      s_phase_started_ms = now_ms;
      g_wdog_test_state = APP_WDOG_TEST_WAIT_RESET;
    }
    else if ((now_ms - s_last_edge_ms) >= WDOG_WDI_TOGGLE_MS)
    {
      bsp_wdog_toggle_wdi();
      s_last_edge_ms = now_ms;
      g_wdog_wdi_edges++;
    }
    return 0U;
  }

  if (g_wdog_test_state == APP_WDOG_TEST_WAIT_RESET)
  {
    if ((now_ms - s_phase_started_ms) >= WDOG_WAIT_RESET_MS)
    {
      finish_test(APP_WDOG_TEST_RESET_TIMEOUT);
    }
    return 0U;
  }

  if ((request != WDOG_TEST_FEED_ONLY) && (request != WDOG_TEST_STOP_FEED))
  {
    return 0U;
  }

  s_mode = request;
  s_phase_started_ms = now_ms;
  s_last_edge_ms = now_ms;
  g_wdog_wdi_edges = 0U;
  bsp_wdog_connect();
  g_wdog_test_state = APP_WDOG_TEST_FEEDING;
  return 1U;
}

void app_wdog_test_cancel(void)
{
  g_wdog_test_request = 0U;
  if ((g_wdog_test_state == APP_WDOG_TEST_FEEDING) ||
      (g_wdog_test_state == APP_WDOG_TEST_WAIT_RESET))
  {
    finish_test(APP_WDOG_TEST_CANCELLED);
  }
}
