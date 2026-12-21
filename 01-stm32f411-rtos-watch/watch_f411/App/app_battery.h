/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_BATTERY_H
#define WATCH_APP_BATTERY_H

#include <stdint.h>

// 心跳任务独占 ADC 并调用此入口，内部按毫秒限频。
void app_battery_step(void);

// GUI 读取最近的有效估算。返回 0 时保持输出参数原值。
uint8_t app_battery_get_percent(uint8_t *percent);
// 电压和估算百分比在同一个临界区内读取，电压单位为 mV。
uint8_t app_battery_get_sample(uint8_t *percent, uint16_t *millivolts);

#endif
