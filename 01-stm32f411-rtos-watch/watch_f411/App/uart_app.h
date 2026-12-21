#ifndef UART_APP_H // 防止板级启动观测接口重复包含
#define UART_APP_H // 标记接口已包含
#include "MyDefine.h" // 依赖全局观察量的定义

int my_printf(UART_HandleTypeDef *huart, const char *format, ...);
HAL_StatusTypeDef uart_rx_start(void);
// 只在亮屏蓝牙详情中允许解析校时命令。
void uart_task(uint8_t sync_open);
// GUI 仅在其他任务完成串口操作后调用这对接口。
uint8_t uart_rx_pause_for_stop(void);
void uart_rx_resume_from_stop(void);


#endif // 结束头文件保护


