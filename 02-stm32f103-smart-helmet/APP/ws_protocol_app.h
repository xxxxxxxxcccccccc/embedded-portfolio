#ifndef __WS_PROTOCOL_APP_H__
#define __WS_PROTOCOL_APP_H__

#include <stdint.h>

void ws_protocol_app_init(void);
void ws_protocol_app_task(void);
void ws_protocol_app_parse_buffer(const uint8_t *buffer, uint16_t length);
void ws_protocol_app_start_spo2_measure(void);

#endif
