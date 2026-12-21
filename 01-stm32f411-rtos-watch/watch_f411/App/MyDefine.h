#ifndef WATCH_F411_MY_DEFINE_H
#define WATCH_F411_MY_DEFINE_H

// HAL 库与 CubeMX 外设接口
#include "main.h"
#include "gpio.h"
#include "spi.h"
#include "usart.h"
#include "rtc.h"

// C 语言标准库
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

// RTOS 任务接口
#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "task.h"
// 组件库
#include "ebtn.h"
#include "ringbuffer.h"
#include "lvgl.h"

// 板级驱动库（BSP）
#include "bsp_clock.h"
#include "bsp_lcd.h"
#include "bsp_power.h"
#include "bsp_touch.h"
#include "bsp_em7028.h"

// 应用层接口（App）
#include "app_bringup.h"
#include "app_clock.h"
#include "app_lvgl.h"
#include "app_task_monitor.h"
#include "app_touch.h"
#include "ebtn_app.h"
#include "uart_app.h"

// 全局观察量的定义与写入由各自模块负责。

// 蓝牙串口观察
extern volatile uint32_t g_uart_rx_bytes; // DMA 搬运到软件接收层的字节数
extern volatile uint32_t g_uart_rx_dropped_bytes; // 软件环缓装不下而丢弃的字节数
extern volatile uint32_t g_uart_rx_errors; // DMA 启动或 UART 接收故障的次数
extern volatile uint32_t g_uart_tx_errors; // 回显发送失败的次数

// 调度与板级运行观察
extern volatile uint32_t g_gui_loop_count;// GUI任务循环次数
extern volatile uint32_t g_heartbeat_loop_count;// 心跳任务循环次数
extern volatile uint32_t g_heartbeat_count;// 心跳计数器，1秒递增一次
extern volatile uint32_t g_gui_stack_min_bytes;// GUI任务历史最小剩余栈
extern volatile uint32_t g_heartbeat_stack_min_bytes;// 心跳任务历史最小剩余栈
extern volatile uint32_t g_f411_core_clock_hz;// STM32F411核心时钟频率，单位Hz
extern volatile uint32_t g_f411_vtor;// STM32F411中断向量表地址，单位字节
extern volatile uint32_t g_f411_tick_ms;// STM32F411内核tick周期，单位毫秒
extern volatile uint32_t g_f411_heartbeat;// STM32F411心跳计数器，1秒递增一次

// 显示与触摸观察
extern volatile uint32_t g_lvgl_stage;// LVGL运行阶段，0=未初始化，1=已初始化，2=已启动
extern volatile uint32_t g_lvgl_flush_count;// LVGL刷新计数器，1次刷新递增一次
extern volatile uint32_t g_lvgl_errors;// LVGL运行错误计数器，1次错误递增一次
extern volatile uint32_t g_lcd_spi_errors;// LCD SPI通信错误计数器，1次错误递增一次
extern volatile uint32_t g_lcd_last_hal_status;// LCD HAL通信最后一次返回状态，0=HAL_OK，非0=错误码
extern volatile uint32_t g_lcd_last_command;// LCD SPI通信最后一次发送的命令字节
extern volatile uint32_t g_touch_stage;// 触摸运行阶段，0=未初始化，1=已初始化，2=已启动
extern volatile uint32_t g_touch_pressed;// 触摸按下状态，0=未按下，1=已按下
extern volatile uint32_t g_touch_x;// 触摸X坐标，单位像素
extern volatile uint32_t g_touch_y;// 触摸Y坐标，单位像素
extern volatile uint32_t g_touch_down_count;// 触摸按下计数器，1次按下递增一次
extern volatile uint32_t g_touch_chip_id;// 触摸芯片ID，0x11=FT6206，0x36=GT911
extern volatile uint32_t g_touch_read_count;// 触摸读取计数器，1次读取递增一次
extern volatile uint32_t g_touch_i2c_failures;// 触摸I2C通信失败计数器，1次失败递增一次
extern volatile uint32_t g_touch_invalid_samples;// 触摸无效采样计数器，1次无效递增一次

// RTC 运行观察
extern volatile uint32_t g_rtc_boot_action;// RTC启动动作，0=未启动，1=已启动，2=已复位
extern volatile uint32_t g_rtc_read_count;// RTC读取计数器，1次读取递增一次
extern volatile uint32_t g_rtc_errors;// RTC运行错误计数器，1次错误递增一次
extern volatile uint32_t g_rtc_hour;// RTC小时，0~23
extern volatile uint32_t g_rtc_minute;// RTC分钟，0~59
extern volatile uint32_t g_rtc_second;// RTC秒钟，0~59
extern volatile uint32_t g_rtc_ui_errors;// RTC用户接口错误计数器，1次错误递增一次

#endif
