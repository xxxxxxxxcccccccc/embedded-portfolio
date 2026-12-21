#include "app_task_monitor.h" // 核对本模块接口
#include "cmsis_os2.h" // 使用任务句柄和以字节返回的栈水位接口
#include <stdint.h> // 明确监测量为32位无符号整数
volatile uint32_t g_gui_loop_count; // GUI任务单独递增，用于Watch观察而非跨任务同步
volatile uint32_t g_heartbeat_count; // 心跳任务单独递增，不能当作精密计时器
volatile uint32_t g_gui_stack_min_bytes; // GUI任务历史最小剩余栈，单位字节，0初值不代表已测得0
volatile uint32_t g_heartbeat_stack_min_bytes; // 心跳任务历史最小剩余栈，单位字节
void app_task_monitor_gui_step(void) // 只在GUI任务上下文中调用
{ // GUI监测开始
  g_gui_loop_count++; // 每完成一次GUI单步增加一次
  g_gui_stack_min_bytes = osThreadGetStackSpace(osThreadGetId()); // 包装层已把原生word转换为字节，不能再乘4
} // GUI监测结束
void app_task_monitor_heartbeat_step(void) // 只在心跳任务上下文中调用
{ // 心跳监测开始
  g_heartbeat_count++; // 每完成一次心跳业务增加一次
  g_heartbeat_stack_min_bytes = osThreadGetStackSpace(osThreadGetId()); // 查询当前心跳任务的历史栈余量字节
} // 心跳监测结束
