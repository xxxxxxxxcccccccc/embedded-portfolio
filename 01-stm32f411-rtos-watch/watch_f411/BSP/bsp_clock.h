#ifndef BSP_CLOCK_H // 防止重复包含RTC板级接口
#define BSP_CLOCK_H // 定义头文件保护
#include <stdint.h>

extern volatile uint32_t g_rtc_wakeup_irq_count;

// 请求写入并读回成功后软件复位，失败时返回调用方。
void bsp_clock_request_upgrade(void);

// 两组各四个字的保留区，避开日历 DR1 和升级请求 DR2。
uint32_t bsp_clock_daily_read(uint8_t index);
uint8_t bsp_clock_daily_write(uint8_t index, uint32_t word);

// 只在初始化或 GUI 任务中调用，保持 HAL 时基可用。
uint8_t bsp_clock_wakeup_stop(void);
uint8_t bsp_clock_wakeup_start_1s(void);

// GUI 退出 STOP 后同步 RTC 影子寄存器。
uint8_t bsp_clock_resync(void); // 明确日历字段和标记位宽
#define BSP_CLOCK_MAGIC 0x52544331U // 本实验RTC1标记，只写RTC_BKP_DR1，不冒用原工程DR0标记
typedef struct // 一次读取到的日历快照
{ // 日历结构开始
  uint8_t year; // 00到99，表示2000到2099年
  uint8_t month; // 1到12
  uint8_t day; // 当月日期，范围由BSP校验
  uint8_t hour; // 24小时制0到23
  uint8_t minute; // 0到59
  uint8_t second; // 0到59
  uint16_t millisecond; // 同一份 RTC 快照的秒内偏移。
  uint8_t weekday; // 周一为 1，周日为 7。
} bsp_clock_time_t; // 结束日历快照类型
uint8_t bsp_clock_read(bsp_clock_time_t *value); // 成功返回1；失败不得使用输出
uint32_t bsp_clock_marker(void); // 读取备份标记，供诊断观察
// 校时只允许 GUI 在运行态执行。日期合法时自动推导星期。
uint8_t bsp_clock_valid(const bsp_clock_time_t *value);
uint8_t bsp_clock_set(const bsp_clock_time_t *value, bsp_clock_time_t *verified);
#endif // 结束RTC板级接口
