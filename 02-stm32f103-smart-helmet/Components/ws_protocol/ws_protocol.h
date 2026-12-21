#ifndef __WS_PROTOCOL_H__
#define __WS_PROTOCOL_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
  WS_PROTOCOL_STATUS_OK = 0,
  WS_PROTOCOL_STATUS_NULL = 1,
  WS_PROTOCOL_STATUS_EMPTY = 2,
  WS_PROTOCOL_STATUS_UNKNOWN = 3
} ws_protocol_status_t;

typedef enum
{
  WS_PROTOCOL_COMMAND_NONE = 0,
  WS_PROTOCOL_COMMAND_MAX30102_ON,
  WS_PROTOCOL_COMMAND_MAX30102_OFF,
  WS_PROTOCOL_COMMAND_SPO2_MEASURE,
  WS_PROTOCOL_COMMAND_MPU6050_ON,
  WS_PROTOCOL_COMMAND_MPU6050_OFF
} ws_protocol_command_t;

typedef void (*ws_protocol_command_callback_t)(ws_protocol_command_t command, void *user_context);

typedef struct
{
  ws_protocol_command_callback_t on_command;
  void *user_context;
} ws_protocol_t;

void ws_protocol_init(ws_protocol_t *protocol);
void ws_protocol_set_callback(ws_protocol_t *protocol,
                              ws_protocol_command_callback_t callback,
                              void *user_context);
ws_protocol_status_t ws_protocol_parse(ws_protocol_t *protocol,
                                       const uint8_t *buffer,
                                       uint16_t length);
ws_protocol_command_t ws_protocol_match_command(const uint8_t *buffer, uint16_t length);
const char *ws_protocol_command_to_string(ws_protocol_command_t command);

#ifdef __cplusplus
}
#endif

#endif
