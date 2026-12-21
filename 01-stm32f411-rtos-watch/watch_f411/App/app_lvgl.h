#ifndef APP_LVGL_H // 避免重复包含
#define APP_LVGL_H // 标记头文件已包含
#include <stdint.h>

// GUI 任务接收来自传感器任务的抬腕通知与 LCD DMA 完成通知。
#define APP_LVGL_WRIST_RAISED_FLAG (1U << 0)
#define APP_LVGL_DMA_DONE_FLAG (1U << 1)

void app_lvgl_init(void); // GPIO及SPI初始化后创建一次显示和共享页面
void app_lvgl_step(void); // 主循环定期调用，不能同时在中断中调用

typedef enum
{
  WATCH_POWER_STARTING,
  WATCH_POWER_SCREEN_ON,
  WATCH_POWER_SCREEN_OFF,
  WATCH_POWER_SHUTDOWN_REQUESTED
} watch_power_state_t;

extern volatile uint32_t g_watch_power_state;

// 显示事务和实体键事件共用 GUI 任务。
void app_lvgl_note_activity(void);
void app_lvgl_return_home(void);
void app_lvgl_toggle_screen(void);
void app_lvgl_shutdown(void);
#endif // 结束头文件保护
