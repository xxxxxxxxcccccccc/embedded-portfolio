#include "app_bringup.h" // 核对本模块公开接口
#include "main.h" // 获取现有HAL和Cortex-M寄存器定义
#include <stdint.h> // 明确Watch观测量的位宽

volatile uint32_t g_f411_core_clock_hz = 0U; // 软件根据时钟配置报告的HCLK，单位Hz
volatile uint32_t g_f411_vtor = 0U; // 记录当前中断向量表基址
volatile uint32_t g_f411_tick_ms = 0U; // 最近一次心跳观察到的HAL毫秒计数
volatile uint32_t g_f411_heartbeat = 0U; // 本次启动以来执行的心跳次数

void app_bringup_init(void) // 只在启动初始化完成后调用一次
{ // 启动信息采样开始
  g_f411_core_clock_hz = HAL_RCC_GetHCLKFreq(); // 读取软件报告值，不冒充外部仪器测得的物理频率
  g_f411_vtor = SCB->VTOR; // 检查独立启动应使用的Flash向量基址
  g_f411_tick_ms = HAL_GetTick(); // 保留初始化结束时的毫秒计数
} // 启动信息采样结束

void app_bringup_step(void)
{ // 心跳处理开始
  g_f411_tick_ms = HAL_GetTick(); // 更新最近观察时间，停核时不以PC等待时间代替它
  g_f411_heartbeat++; // 用计数持续增长确认程序循环仍在运行
} // 心跳处理结束
