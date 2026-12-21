/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_APP_WRIST_H
#define WATCH_APP_WRIST_H

#include <stdint.h>

// 仅由传感器任务提交三轴原始计数。返回 1 表示刚进入看表姿势。
uint8_t app_wrist_step(int16_t raw_x, int16_t raw_y, int16_t raw_z);
// 由传感器任务在样本流中断时撤回姿势基线，保留累计次数。
void app_wrist_reset_stream(void);
// 用于息屏时记录当前事件序号，即使尚未建立有效姿势也可读取。
uint32_t app_wrist_raise_count(void);
// 由 GUI 任务读取一致的累计次数；获得有效姿势后才返回 1。
uint8_t app_wrist_get_raise_count(uint32_t *count);

#endif
