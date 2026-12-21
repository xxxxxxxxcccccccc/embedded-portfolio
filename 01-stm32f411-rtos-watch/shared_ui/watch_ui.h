#ifndef WATCH_UI_H
#define WATCH_UI_H

#include <stdint.h>

// 由共享界面触发、平台层按硬件能力响应的动作编号
#define WATCH_UI_ACTION_SLEEP_SCREEN 1U
#define WATCH_UI_ACTION_WRIST_ON 2U
#define WATCH_UI_ACTION_WRIST_OFF 3U
#define WATCH_UI_ACTION_SHUTDOWN 4U
#define WATCH_UI_ACTION_COMPASS_CALIBRATE 5U
#define WATCH_UI_ACTION_UPGRADE 6U
#define WATCH_UI_ACTION_QUIET_ON 7U
#define WATCH_UI_ACTION_QUIET_OFF 8U
#define WATCH_UI_ACTION_CHANGE_TIMEOUT 9U

typedef void (*watch_ui_action_cb_t)(uint8_t action_id);

typedef enum
{
  WATCH_UI_COMPASS_UNCALIBRATED,
  WATCH_UI_COMPASS_WAIT_SAMPLE,
  WATCH_UI_COMPASS_NEED_LEVEL,
  WATCH_UI_COMPASS_CALIBRATING,
  WATCH_UI_COMPASS_READY,
  WATCH_UI_COMPASS_RETRY,
  WATCH_UI_COMPASS_DISTURBED
} watch_ui_compass_state_t;

// 平台完成 LVGL 显示与输入注册后调用一次
void watch_ui_create(void);
// 由 GUI 上下文调用，关闭覆盖层并返回表盘。
void watch_ui_return_home(void);
// 只对应用计时器补偿平台 HAL tick 未覆盖的 STOP 毫秒数。
uint8_t watch_ui_timer_is_running(void);
void watch_ui_add_stopped_time(uint32_t milliseconds);

// 平台时间输入接口：有效范围 0..23 / 0..59 / 0..59，成功返回 1
uint8_t watch_ui_set_clock(uint8_t hour, uint8_t minute, uint8_t second);
// 日期与同一次 RTC 读取的时间配对，weekday 为周一到周日的 1..7。
void watch_ui_set_date(uint8_t month, uint8_t day, uint8_t weekday);
void watch_ui_clock_error(void);

// 平台传感器与外设状态注入接口（未发布有效数据时显示缺省值）
void watch_ui_set_wrist_raises(uint32_t count);
void watch_ui_set_steps(uint32_t steps, uint8_t available);
void watch_ui_set_idle_seconds(uint8_t seconds);
void watch_ui_restore_preferences(uint8_t wrist, uint8_t quiet);
void watch_ui_set_pulse(uint8_t bpm, uint32_t day_key);
uint32_t watch_ui_focus_remaining(void);
// 心率页与蓝牙采样窗口由平台据此控制光学采样。
uint8_t watch_ui_heart_is_open(void);
void watch_ui_pulse_paused(void);
void watch_ui_set_optical(uint16_t raw_counts, uint8_t gate_state);
void watch_ui_set_battery(uint8_t percent, uint8_t available);
// 电压使用与电量百分比同一帧的 ADC 估算值，单位为 mV。
void watch_ui_set_battery_voltage(uint8_t percent, uint16_t millivolts, uint8_t available);
// 单位为 0.1 °C 和 0.1 %RH，available 为 0 时显示缺省值。
void watch_ui_set_temperature_humidity(int16_t temperature_x10, uint16_t humidity_x10, uint8_t available);
// 传入 Pa，界面按 hPa 显示。气压有效性独立于温湿度。
void watch_ui_set_pressure(uint32_t pressure_pa, uint8_t available);
void watch_ui_set_ble_rx_bytes(uint32_t rx_bytes);
uint8_t watch_ui_bluetooth_is_open(void);
void watch_ui_time_sync_result(uint8_t success);
// 平台只在指南针详情打开时计算并发布磁航向。
uint8_t watch_ui_compass_is_open(void);
void watch_ui_set_compass(watch_ui_compass_state_t state, uint16_t heading_deg);
uint8_t watch_ui_magnetometer_is_open(void);
// 仅在磁力计详情显示传感器同一帧的三轴值，单位为 0.1 µT。
void watch_ui_set_magnetometer(int16_t x_x10, int16_t y_x10, int16_t z_x10, uint8_t available);
// 仅支持 Bootloader 的平台启用系统页入口。
void watch_ui_enable_upgrade(void);
void watch_ui_upgrade_failed(void);
void watch_ui_set_action_cb(watch_ui_action_cb_t cb);

#endif
