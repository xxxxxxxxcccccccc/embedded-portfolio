#ifndef APP_TOUCH_H // 防止重复包含
#define APP_TOUCH_H // 定义输入适配接口保护
#include <stdint.h>

void app_touch_init(void); // 显示器注册完成后，由唯一GUI任务调用一次

// 仅由 GUI 任务调用，恢复时等旧触摸松开。
void app_touch_set_enabled(uint8_t enabled);
#endif // 结束头文件保护
