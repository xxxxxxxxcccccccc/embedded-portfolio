/* SPDX-License-Identifier: GPL-3.0-only */ // 本轮教学代码的许可证标识
#ifndef APP_LCD_TEST_H // 防止重复包含显示实验接口
#define APP_LCD_TEST_H // 定义当前模块头文件保护宏
#include <stdint.h>
void app_lcd_test_init(void); // main在GPIO和SPI1就绪后调用一次
void app_lcd_test_step(void); // main每轮调用一次，切换画面或仅切换背光
uint8_t app_lcd_dma_test_run(void); // 面板初始化后由 GUI 任务调用
#endif // 结束显示实验头文件保护
