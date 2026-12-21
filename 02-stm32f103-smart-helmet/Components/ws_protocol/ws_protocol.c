#include "ws_protocol.h"

#include <string.h>

typedef struct
{
  const char *text;
  ws_protocol_command_t command;
} ws_protocol_command_map_t;

static const ws_protocol_command_map_t ws_protocol_command_map[] =
{
  {"MAX30102_ON", WS_PROTOCOL_COMMAND_MAX30102_ON},
  {"MAX30102_OFF", WS_PROTOCOL_COMMAND_MAX30102_OFF},
  {"SPO2_MEASURE", WS_PROTOCOL_COMMAND_SPO2_MEASURE},
  {"MPU6050_ON", WS_PROTOCOL_COMMAND_MPU6050_ON},
  {"MPU6050_OFF", WS_PROTOCOL_COMMAND_MPU6050_OFF},
};

static uint8_t ws_protocol_is_space(uint8_t ch)
{
  return (uint8_t)((ch == ' ') || (ch == '\r') || (ch == '\n') || (ch == '\t'));
}

static void ws_protocol_trim(const uint8_t *buffer,
                             uint16_t length,
                             const uint8_t **trimmed_buffer,
                             uint16_t *trimmed_length)
{
  uint16_t start = 0U;
  uint16_t end = length;

  while ((start < end) && (ws_protocol_is_space(buffer[start]) != 0U))
  {
    start++;
  }

  while ((end > start) && (ws_protocol_is_space(buffer[end - 1U]) != 0U))
  {
    end--;
  }

  *trimmed_buffer = &buffer[start];
  *trimmed_length = (uint16_t)(end - start);
}

void ws_protocol_init(ws_protocol_t *protocol)
{
  if (protocol == 0)
  {
    return;
  }

  protocol->on_command = 0;
  protocol->user_context = 0;
}

void ws_protocol_set_callback(ws_protocol_t *protocol,
                              ws_protocol_command_callback_t callback,
                              void *user_context)
{
  if (protocol == 0)
  {
    return;
  }

  protocol->on_command = callback;
  protocol->user_context = user_context;
}

ws_protocol_status_t ws_protocol_parse(ws_protocol_t *protocol,
                                       const uint8_t *buffer,
                                       uint16_t length)
{
  ws_protocol_command_t command;

  if ((protocol == 0) || (buffer == 0))
  {
    return WS_PROTOCOL_STATUS_NULL;
  }

  if (length == 0U)
  {
    return WS_PROTOCOL_STATUS_EMPTY;
  }

  command = ws_protocol_match_command(buffer, length);
  if (command == WS_PROTOCOL_COMMAND_NONE)
  {
    return WS_PROTOCOL_STATUS_UNKNOWN;
  }

  if (protocol->on_command != 0)
  {
    protocol->on_command(command, protocol->user_context);
  }

  return WS_PROTOCOL_STATUS_OK;
}

ws_protocol_command_t ws_protocol_match_command(const uint8_t *buffer, uint16_t length)
{
  const uint8_t *trimmed_buffer;
  uint16_t trimmed_length;
  uint32_t index;

  if ((buffer == 0) || (length == 0U))
  {
    return WS_PROTOCOL_COMMAND_NONE;
  }

  ws_protocol_trim(buffer, length, &trimmed_buffer, &trimmed_length);
  if (trimmed_length == 0U)
  {
    return WS_PROTOCOL_COMMAND_NONE;
  }

  for (index = 0U; index < (sizeof(ws_protocol_command_map) / sizeof(ws_protocol_command_map[0])); index++)
  {
    const char *text = ws_protocol_command_map[index].text;
    uint16_t text_length = (uint16_t)strlen(text);

    if ((trimmed_length == text_length) &&
        (memcmp(trimmed_buffer, text, text_length) == 0))
    {
      return ws_protocol_command_map[index].command;
    }
  }

  return WS_PROTOCOL_COMMAND_NONE;
}

const char *ws_protocol_command_to_string(ws_protocol_command_t command)
{
  uint32_t index;

  for (index = 0U; index < (sizeof(ws_protocol_command_map) / sizeof(ws_protocol_command_map[0])); index++)
  {
    if (ws_protocol_command_map[index].command == command)
    {
      return ws_protocol_command_map[index].text;
    }
  }

  return "UNKNOWN";
}
