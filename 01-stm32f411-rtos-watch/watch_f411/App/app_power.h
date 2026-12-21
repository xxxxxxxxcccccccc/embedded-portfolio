#ifndef WATCH_APP_POWER_H
#define WATCH_APP_POWER_H

#include <stdint.h>

// 改为 0 可对照单纯关背光的行为。
#define APP_POWER_KEY2_STOP 1

void app_power_init(void);
// GUI 完成 LCD 传输后请求升级，未能复位时返回。
void app_power_request_upgrade(void);
void app_power_heartbeat_checkpoint(void);
typedef enum
{
  APP_POWER_WAKE_NONE,
  APP_POWER_WAKE_KEY2,
  APP_POWER_WAKE_WRIST,
  APP_POWER_WAKE_FOCUS
} app_power_wake_source_t;

typedef uint8_t (*app_power_fifo_service_t)(const void *context, uint8_t check_wrist);

// FIFO 回调只在传感器任务的停靠点执行，返回 1 表示 FIFO 仍可供抬腕判断。
void app_power_sensor_checkpoint(app_power_fifo_service_t service_fifo, const void *context);
// 传感器两次 I²C 批读之间检查，允许 KEY2 或休眠取消提前收尾。
uint8_t app_power_fifo_should_continue(void);
uint8_t app_power_sensor_parking(void);
void app_power_sensor_offline(void);
// GUI 保证 LCD DMA 已完成。baseline 是本轮息屏前的抬腕事件序号。
// GUI 在每次黑屏批读完成后检查日期与专注截止时间。
typedef uint8_t (*app_power_tick_fn_t)(void);
app_power_wake_source_t app_power_wait_for_wake(uint8_t check_wrist, uint32_t baseline,
                                               app_power_tick_fn_t on_tick);

#endif
