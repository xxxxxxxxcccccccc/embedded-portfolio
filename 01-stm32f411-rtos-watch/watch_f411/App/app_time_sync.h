#ifndef APP_TIME_SYNC_H
#define APP_TIME_SYNC_H

#include <stdint.h>

// 仅 GUI 调用。离开校时页、息屏或串口丢包后必须清除半行。
void app_time_sync_reset(void);
void app_time_sync_feed(const uint8_t *data, uint16_t length, uint32_t now_ms);

#endif
