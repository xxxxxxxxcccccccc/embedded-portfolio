/* SPDX-License-Identifier: GPL-3.0-only */ // 引脚和寄存器依据OV-Watch资料，许可见同目录LICENSE-OV-Watch.txt
#ifndef BSP_TOUCH_H // 防止重复包含
#define BSP_TOUCH_H // 定义头文件保护
#include <stdint.h> // 使用明确位宽
typedef struct // 一次有效读出的触摸快照
{ // 快照结构开始
  uint16_t x; // 原始逻辑横坐标，单位像素
  uint16_t y; // 原始逻辑纵坐标，单位像素
  uint8_t pressed; // 1单指按下、0松开
} bsp_touch_sample_t; // 结束快照类型定义
uint8_t bsp_touch_init(void); // GPIO就绪后复位并读取身份寄存器，返回1或0
uint8_t bsp_touch_read(bsp_touch_sample_t *sample); // 返回1表示有效快照，0表示本次不可用，失败时不能使用输出
#endif // 结束头文件保护
