#ifndef APP_TASK_MONITOR_H // 防止重复展开任务监测接口
#define APP_TASK_MONITOR_H // 定义本模块头文件保护
#include <stdint.h>
extern volatile uint32_t g_gui_stack_min_bytes;
extern volatile uint32_t g_heartbeat_stack_min_bytes;
void app_task_monitor_gui_step(void); // 只允许GUI任务调用，更新自己的计数和栈水位
void app_task_monitor_heartbeat_step(void); // 只允许心跳任务调用，更新自己的计数和栈水位
#endif // 结束任务监测接口保护
