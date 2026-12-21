#ifndef APP_CLOCK_H // 防止重复包含板级接口
#define APP_CLOCK_H // 定义头文件保护

#include <stdint.h>

void app_clock_init(void);
void app_clock_step(void);
void app_clock_request_refresh(void);
// GUI 在 STOP 前后及黑屏批读后核对日期，32 位毫秒值按无符号差计算。
uint8_t app_clock_read_ms(uint32_t *value);




#endif // 结束板级接口
