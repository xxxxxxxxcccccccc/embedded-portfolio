#include "app_lcd_test.h"
#include "app_lvgl.h" // 核对公开接口
#include "main.h" // 使用HAL时间及生成的基础定义
#include "bsp_power.h"
#include "bsp_lcd.h" // 唯一屏幕像素发送接口
#include "lvgl.h" // LVGL8.2显示与时间接口
#include "watch_ui.h" // 与Ubuntu复用同一份页面
#include "app_touch.h" // 引用触摸输入适配，由唯一GUI任务初始化和处理
#include "app_clock.h"
#include "app_daily.h"
#include "uart_app.h"
#include "app_compass.h"
#include "app_magnetometer.h"
#include "app_battery.h"
#include "bsp_lsm303.h"
#include "app_power.h"
#include "ebtn_app.h"
#include "app_optical_gate.h"
#include "app_sensor.h"
#include "app_wrist.h"
#include "app_wdog_test.h"
#include "cmsis_os2.h"

extern volatile uint32_t g_uart_rx_bytes;

#define LCD_DMA_STARTUP_TEST 0U // 设为 1 时在表盘前显示单次 DMA 测试红条
#define LCD_DRAW_BUFFER_PIXELS (BSP_LCD_WIDTH * 28U) // 28行整除280像素高度，10条带双缓冲重叠渲染与DMA发送
#define LCD_FLUSH_TIMEOUT_MS 100U

#if (LV_COLOR_DEPTH != 16) || (LV_COLOR_16_SWAP != 1)
#error "SPI DMA flush requires RGB565 with the high byte first"
#endif

volatile uint32_t g_watch_power_state;
volatile uint32_t g_wrist_wake_count;
volatile uint32_t g_screen_idle_ms;
volatile uint32_t g_screen_auto_sleep_count;
volatile uint32_t g_lvgl_stage; // 1初始化中、2运行、3故障停止
volatile uint32_t g_lvgl_flush_count; // 成功发送的区域数，不等于完整帧数
volatile uint32_t g_lvgl_errors; // 初始化或像素发送错误累计
// LVGL 轮换绘制缓冲，DMA 发送期间保留当前区域的像素。
static lv_color_t s_pixels_a[LCD_DRAW_BUFFER_PIXELS];
static lv_color_t s_pixels_b[LCD_DRAW_BUFFER_PIXELS];
static lv_disp_draw_buf_t s_draw_buffer; // 注册后LVGL持续引用的缓冲描述
static lv_disp_drv_t s_driver; // 显示驱动描述
static lv_disp_t *s_display;
static uint32_t s_last_ms; // 上次处理前采样的HAL毫秒时间

// BSP 中断发布传输结果并通过线程标志唤醒，GUI 任务统一向 LVGL 归还缓冲。
static osThreadId_t s_gui_thread;
static uint8_t s_flush_pending;
static uint32_t s_flush_started_ms;

static void on_lcd_dma_done(void)
{
  if (s_gui_thread != NULL)
  {
    (void)osThreadFlagsSet(s_gui_thread, APP_LVGL_DMA_DONE_FLAG);
  }
}

static void display_flush_failed(lv_disp_drv_t *driver)
{
  app_wdog_test_cancel();
  app_sensor_request_optical(0U);
  g_lvgl_errors++;
  g_lvgl_stage = 3U;
  g_watch_power_state = WATCH_POWER_SCREEN_OFF;
  bsp_lcd_set_backlight(0U);
  lv_disp_flush_ready(driver);
}

static void display_wait(lv_disp_drv_t *driver)
{
  if (s_flush_pending == 0U)
  {
    return;
  }

  while (g_lcd_dma_state == BSP_LCD_DMA_BUSY)
  {
    uint32_t elapsed = HAL_GetTick() - s_flush_started_ms;
    if (elapsed >= LCD_FLUSH_TIMEOUT_MS)
    {
      bsp_lcd_dma_abort_if_busy();
      break;
    }
    (void)osThreadFlagsWait(APP_LVGL_DMA_DONE_FLAG, osFlagsWaitAny, LCD_FLUSH_TIMEOUT_MS - elapsed);
  }

  s_flush_pending = 0U;
  if (g_lcd_dma_state == BSP_LCD_DMA_DONE)
  {
    g_lvgl_flush_count++;
    lv_disp_flush_ready(driver);
  }
  else
  {
    display_flush_failed(driver);
  }
}

static void display_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *colors)
{
  uint16_t width;
  uint16_t height;
  uint32_t pixel_count;

  // LVGL 可能仍在处理本轮的剩余区域，故障后只解除对应的等待。
  if (g_lvgl_stage != 2U)
  {
    lv_disp_flush_ready(driver);
    return;
  }

  if ((area->x1 < 0) || (area->y1 < 0) || (area->x2 >= (lv_coord_t)BSP_LCD_WIDTH) ||
      (area->y2 >= (lv_coord_t)BSP_LCD_HEIGHT) || (area->x2 < area->x1) ||
      (area->y2 < area->y1))
  {
    display_flush_failed(driver);
    return;
  }

  width = (uint16_t)(area->x2 - area->x1 + 1);
  height = (uint16_t)(area->y2 - area->y1 + 1);
  pixel_count = (uint32_t)width * height;
  if (pixel_count > LCD_DRAW_BUFFER_PIXELS)
  {
    display_flush_failed(driver);
    return;
  }

  // 启动前先清除上一条带可能残留的完成标志，避免提前唤醒。
  (void)osThreadFlagsClear(APP_LVGL_DMA_DONE_FLAG);

  // F411 的 LVGL 已按屏幕所需的字节序生成 RGB565，DMA 直接读取绘制缓冲。
  if (bsp_lcd_dma_start((uint16_t)area->x1, (uint16_t)area->y1, width, height,
                        (const uint8_t *)colors, (uint16_t)(pixel_count * 2U)) == 0U)
  {
    display_flush_failed(driver);
    return;
  }

  s_flush_started_ms = HAL_GetTick();
  s_flush_pending = 1U;
}

void app_lvgl_note_activity(void)
{
  if ((g_watch_power_state == WATCH_POWER_SCREEN_ON) && (g_lvgl_stage == 2U))
  {
    lv_disp_trig_activity(s_display);
    g_screen_idle_ms = 0U;
  }
}

static void sleep_screen(void);
static uint32_t s_focus_wait_ms;
static uint32_t s_stop_rtc_start;

static uint8_t wrist_enabled(void)
{
  return app_daily_wrist() && !app_daily_quiet();
}

static uint8_t screen_off_tick(void)
{
  uint32_t now;
  uint32_t total;

  if (!app_clock_read_ms(&now)) return 0U;
  if (app_sensor_get_step_count(&total)) (void)app_daily_update(total);
  return s_focus_wait_ms && now - s_stop_rtc_start >= s_focus_wait_ms;
}
typedef enum
{
  SCREEN_STOP_NONE,
  SCREEN_STOP_KEY2,
  SCREEN_STOP_AUTO
} screen_stop_request_t;

static screen_stop_request_t s_stop_request;
static uint8_t s_upgrade_requested;
static uint32_t s_stop_wrist_baseline;

static void on_watch_ui_action(uint8_t action_id)
{
  if ((action_id == WATCH_UI_ACTION_SLEEP_SCREEN) && (g_watch_power_state == WATCH_POWER_SCREEN_ON))
  {
    sleep_screen();
    s_stop_request = APP_POWER_KEY2_STOP != 0 ? SCREEN_STOP_KEY2 : SCREEN_STOP_NONE;
  }
  else if (action_id == WATCH_UI_ACTION_UPGRADE)
  {
    // 先让 LVGL 结束当前事件和最后一次屏幕刷新。
    s_upgrade_requested = 1U;
  }
  else if (action_id == WATCH_UI_ACTION_SHUTDOWN)
  {
    app_lvgl_shutdown();
  }
  else if (action_id == WATCH_UI_ACTION_WRIST_ON)
  {
    app_daily_preferences(1U, app_daily_quiet());
  }
  else if (action_id == WATCH_UI_ACTION_WRIST_OFF)
  {
    app_daily_preferences(0U, app_daily_quiet());
  }
  else if (action_id == WATCH_UI_ACTION_QUIET_ON || action_id == WATCH_UI_ACTION_QUIET_OFF)
  {
    app_daily_preferences(app_daily_wrist(), action_id == WATCH_UI_ACTION_QUIET_ON);
  }
  else if (action_id == WATCH_UI_ACTION_CHANGE_TIMEOUT)
  {
    app_daily_cycle_idle();
    watch_ui_set_idle_seconds(app_daily_idle_seconds());
  }
  else if (action_id == WATCH_UI_ACTION_COMPASS_CALIBRATE)
  {
    app_compass_start_calibration(osKernelGetTickCount());
  }
}

static void refresh_compass(void)
{
  static const watch_ui_compass_state_t states[] = {
    WATCH_UI_COMPASS_UNCALIBRATED, WATCH_UI_COMPASS_WAIT_SAMPLE, WATCH_UI_COMPASS_NEED_LEVEL,
    WATCH_UI_COMPASS_CALIBRATING, WATCH_UI_COMPASS_READY, WATCH_UI_COMPASS_RETRY, WATCH_UI_COMPASS_DISTURBED
  };

  if (watch_ui_compass_is_open() != 0U)
  {
    uint16_t heading_deg = 0U;
    app_compass_status_t status = app_compass_step(osKernelGetTickCount(), &heading_deg);

    watch_ui_set_compass(states[status], heading_deg);
  }
  else
  {
    app_compass_cancel_calibration();
    if (watch_ui_magnetometer_is_open() != 0U)
    {
      app_magnetometer_sample_t sample = {0};
      uint8_t valid = app_magnetometer_get_sample(&sample);

      // 1 gauss 等于 100 µT。传给共享界面的单位为 0.1 µT。
      int16_t x = (int16_t)((int32_t)sample.x * 1000 / BSP_LSM303_XY_COUNTS_PER_GAUSS);
      int16_t y = (int16_t)((int32_t)sample.y * 1000 / BSP_LSM303_XY_COUNTS_PER_GAUSS);
      int16_t z = (int16_t)((int32_t)sample.z * 1000 / BSP_LSM303_Z_COUNTS_PER_GAUSS);

      watch_ui_set_magnetometer(x, y, z, valid);
    }
  }
}

static void refresh_sensor_data(void)
{
  app_optical_sample_t optical;
  uint32_t steps = 0U;
  uint8_t available = app_sensor_get_step_count(&steps);
  uint8_t percent = 0U;
  uint16_t battery_mv = 0U;
  uint8_t battery_available = app_battery_get_sample(&percent, &battery_mv);
  int16_t temperature_x10 = 0;
  uint16_t humidity_x10 = 0U;
  uint8_t environment_available = app_sensor_get_temperature_humidity(&temperature_x10, &humidity_x10);

  uint32_t pressure_pa = 0U;
  uint8_t pressure_available = app_sensor_get_pressure(&pressure_pa);

  watch_ui_set_temperature_humidity(temperature_x10, humidity_x10, environment_available);
  watch_ui_set_pressure(pressure_pa, pressure_available);
  if (available) steps = app_daily_update(steps);
  watch_ui_set_steps(steps, available && app_daily_available());
  if (watch_ui_heart_is_open() || watch_ui_bluetooth_is_open())
  {
    app_sensor_request_optical(1U);
    app_sensor_optical(&optical);
    watch_ui_set_optical(optical.raw, optical.gate);
    watch_ui_set_pulse(optical.bpm, app_daily_day_key());
  }
  else
  {
    app_sensor_request_optical(0U);
    watch_ui_pulse_paused();
    watch_ui_set_pulse(0U, app_daily_day_key());
  }
  watch_ui_set_battery_voltage(percent, battery_mv, battery_available);
  watch_ui_set_ble_rx_bytes(g_uart_rx_bytes);
}

void app_lvgl_init(void) // 仅由GUI任务初始化一次
{ // GUI初始化开始
  g_lvgl_stage = 1U; // 开始初始化
  s_gui_thread = osThreadGetId();
  bsp_lcd_set_dma_done_cb(on_lcd_dma_done);
  if (bsp_lcd_init() == 0U) // 复用已验证屏幕初始化
  { // 面板初始化失败
    g_lvgl_errors++; // 保留错误证据
    g_lvgl_stage = 3U; // 不创建或处理后续界面
    return; // 停止初始化
  } // 面板初始化失败结束
#if LCD_DMA_STARTUP_TEST
  if (app_lcd_dma_test_run() == 0U)
  {
    g_lvgl_errors++;
    g_lvgl_stage = 3U;
    return;
  }
#endif
  lv_init(); // 初始化LVGL内存池和内部模块
  lv_disp_draw_buf_init(&s_draw_buffer, s_pixels_a, s_pixels_b, LCD_DRAW_BUFFER_PIXELS);
  lv_disp_drv_init(&s_driver); // 填入LVGL显示驱动默认值
  s_driver.hor_res = BSP_LCD_WIDTH;
  s_driver.ver_res = BSP_LCD_HEIGHT;
  s_driver.draw_buf = &s_draw_buffer; // 注册持久的局部绘制缓冲
  s_driver.flush_cb = display_flush;
  s_driver.wait_cb = display_wait; // 上一块还在发时，等待并归还它的缓冲
  s_display = lv_disp_drv_register(&s_driver);
  if (s_display == NULL)
  { // 注册失败开始
    g_lvgl_errors++; // 记录注册失败
    g_lvgl_stage = 3U; // 停止后续处理
    return; // 保持背光关闭
  } // 注册失败结束
  app_touch_init(); // 显示器注册成功后，初始化触摸并注册LVGL输入设备，只执行一次
  app_compass_init();
  watch_ui_create(); // 复用Ubuntu已验证的表盘，由已注册触摸提供输入
  app_daily_init();
  watch_ui_set_idle_seconds(app_daily_idle_seconds());
  watch_ui_restore_preferences(app_daily_wrist(), app_daily_quiet());
  watch_ui_set_action_cb(on_watch_ui_action);
#if defined(WATCH_APP_VTOR) && (WATCH_APP_VTOR == 0x0800C000U)
  watch_ui_enable_upgrade();
#endif
  app_clock_init();
  app_clock_request_refresh();
  app_clock_step();
  watch_ui_set_optical(0U, 0U);
  refresh_sensor_data(); // 板端首帧由真实数据接口接管。
  s_last_ms = HAL_GetTick(); // 创建完成后采样平台时间起点
  g_lvgl_stage = 2U; // 允许首次绘制
  lv_timer_handler();
  display_wait(&s_driver); // 最后一个区域也发送完成后才开背光
  if (g_lvgl_stage == 2U) // 首屏没有发送错误才点亮
  { // 首屏成功开始
    bsp_lcd_set_backlight(1U); // 显示首帧
    g_watch_power_state = WATCH_POWER_SCREEN_ON;
    app_lvgl_note_activity();
  } // 首屏成功结束
} // GUI初始化结束
static void refresh_display(void)
{
  uint32_t now = HAL_GetTick();
  uint32_t wrist_raises;

  // HAL tick 推进 LVGL；STOP 暂停的时间单独补给正在运行的应用计时器。
  lv_tick_inc(now - s_last_ms);
  s_last_ms = now;
  app_clock_step();
  refresh_sensor_data();
  refresh_compass();
  if (app_wrist_get_raise_count(&wrist_raises) != 0U)
  {
    watch_ui_set_wrist_raises(wrist_raises);
  }
  lv_timer_handler();
  display_wait(&s_driver);
}

static uint8_t take_wrist_raise(void)
{
  uint32_t flags = osThreadFlagsWait(APP_LVGL_WRIST_RAISED_FLAG, osFlagsWaitAny, 0U);

  return ((flags & osFlagsError) == 0U) && ((flags & APP_LVGL_WRIST_RAISED_FLAG) != 0U);
}

static void sleep_screen(void)
{
  app_wdog_test_cancel();
  app_sensor_request_optical(0U);
  watch_ui_pulse_paused();
  uart_task(0U);
  bsp_lcd_set_backlight(0U);
  app_touch_set_enabled(0U);
  // 消费亮屏期间残留的通知，避免刚息屏就被旧动作重新点亮。
  (void)take_wrist_raise();
  g_watch_power_state = WATCH_POWER_SCREEN_OFF;
}

static uint8_t wake_screen(void)
{
  // 按键和抬腕共用唤醒顺序，先完成界面刷新，再恢复背光和触摸。
  app_clock_request_refresh();
  refresh_display();
  if (g_lvgl_stage != 2U)
  {
    return 0U;
  }

  app_touch_set_enabled(1U);
  bsp_lcd_set_backlight(1U);
  g_watch_power_state = WATCH_POWER_SCREEN_ON;
  app_lvgl_note_activity();
  return 1U;
}

void app_lvgl_step(void)
{
  uint8_t raised = take_wrist_raise();

  uart_task(g_lvgl_stage == 2U && g_watch_power_state == WATCH_POWER_SCREEN_ON &&
            watch_ui_bluetooth_is_open());

  if (g_lvgl_stage != 2U)
  {
    return;
  }
  if (g_watch_power_state == WATCH_POWER_SCREEN_ON)
  {
    if (app_wdog_test_step(HAL_GetTick()) != 0U)
    {
      app_lvgl_note_activity();
    }
    refresh_display();
    if ((g_lvgl_stage == 2U) && (g_watch_power_state == WATCH_POWER_SCREEN_ON))
    {
      if (s_upgrade_requested != 0U)
      {
        s_upgrade_requested = 0U;
        app_wdog_test_cancel();
        app_power_request_upgrade();
        watch_ui_upgrade_failed();
        app_lvgl_note_activity();
      }
      if ((raised != 0U) && (wrist_enabled() != 0U))
      {
        app_lvgl_note_activity(); // 亮屏期间重新抬腕也开启一轮观看时间。
      }
      // 先让 LVGL 处理本轮触摸，再判断无操作时长。
      g_screen_idle_ms = lv_disp_get_inactive_time(s_display);
      // 心率页给出一次完整测量的时间，不干预 KEY2 或更长的用户设置。
      if (g_screen_idle_ms >= (uint32_t)app_daily_idle_seconds() * 1000U &&
          (!watch_ui_heart_is_open() || g_screen_idle_ms >= 60000U))
      {
        s_stop_wrist_baseline = app_wrist_raise_count();
        sleep_screen();
        s_stop_request = SCREEN_STOP_AUTO;
        g_screen_auto_sleep_count++;
      }
    }
  }
  else if (g_watch_power_state == WATCH_POWER_SCREEN_OFF)
  {
    screen_stop_request_t request = s_stop_request;
    app_power_wake_source_t source = APP_POWER_WAKE_NONE;

    if (request != SCREEN_STOP_NONE)
    {
      uint8_t check_wrist = (request == SCREEN_STOP_AUTO) && (wrist_enabled() != 0U);

      s_stop_request = SCREEN_STOP_NONE;
      // FIFO 暂不可用时保持普通息屏，让运行态直读仍可识别抬腕。
      if ((check_wrist == 0U) || (app_sensor_fifo_wrist_available() != 0U))
      {
        uint32_t rtc_start = 0U;
        uint8_t measure = watch_ui_timer_is_running() && app_clock_read_ms(&rtc_start) != 0U;
        uint32_t hal_start = HAL_GetTick();

        s_focus_wait_ms = measure && !app_daily_quiet() ? watch_ui_focus_remaining() : 0U;
        s_stop_rtc_start = rtc_start;
        source = app_power_wait_for_wake(check_wrist, s_stop_wrist_baseline, screen_off_tick);
        if (measure != 0U)
        {
          uint32_t rtc_now;
          uint32_t hal_elapsed = HAL_GetTick() - hal_start;

          if (app_clock_read_ms(&rtc_now) != 0U)
          {
            uint32_t rtc_elapsed = rtc_now - rtc_start;

            // HAL 已计过的唤醒与停靠开销只保留一次，小幅负差来自刻度取整。
            if (rtc_elapsed > hal_elapsed && rtc_elapsed - hal_elapsed < 0x80000000U)
            {
              watch_ui_add_stopped_time(rtc_elapsed - hal_elapsed);
            }
          }
        }
      }
    }
    if (source == APP_POWER_WAKE_KEY2)
    {
      key_require_release();
      (void)wake_screen();
    }
    else if (source == APP_POWER_WAKE_FOCUS)
    {
      (void)wake_screen();
    }
    else if ((source == APP_POWER_WAKE_WRIST) ||
             ((request != SCREEN_STOP_KEY2) && (raised != 0U) && (wrist_enabled() != 0U)))
    {
      if (wake_screen() != 0U)
      {
        g_wrist_wake_count++;
      }
    }
  }
}

void app_lvgl_return_home(void)
{
  if ((g_lvgl_stage == 2U) && (g_watch_power_state == WATCH_POWER_SCREEN_ON))
  {
    watch_ui_return_home();
    app_lvgl_note_activity();
  }
}

void app_lvgl_toggle_screen(void)
{
  if (g_lvgl_stage != 2U)
  {
    return;
  }
  if (g_watch_power_state == WATCH_POWER_SCREEN_ON)
  {
    display_wait(&s_driver);
    if (g_lvgl_stage == 2U)
    {
      sleep_screen();
      s_stop_request = APP_POWER_KEY2_STOP != 0 ? SCREEN_STOP_KEY2 : SCREEN_STOP_NONE;
    }
  }
  else if (g_watch_power_state == WATCH_POWER_SCREEN_OFF)
  {
    s_stop_request = SCREEN_STOP_NONE;
    (void)wake_screen();
  }
}

void app_lvgl_shutdown(void)
{
  if (g_watch_power_state == WATCH_POWER_SHUTDOWN_REQUESTED)
  {
    return;
  }

  app_wdog_test_cancel();
  bsp_lcd_set_backlight(0U);
  app_touch_set_enabled(0U);
  g_watch_power_state = WATCH_POWER_SHUTDOWN_REQUESTED;
  bsp_power_release_hold();
}
