/* SPDX-License-Identifier: GPL-3.0-only */
#include "boot_ymodem.h"
#include "boot_app.h"
#include "bsp_upgrade.h"
#include "usart.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define YM_SOH 0x01U
#define YM_STX 0x02U
#define YM_EOT 0x04U
#define YM_ACK 0x06U
#define YM_NAK 0x15U
#define YM_CAN 0x18U
#define YM_CRC_REQUEST 0x43U
#define YM_SHORT_BYTES 128U
#define YM_LONG_BYTES 1024U
#define YM_OVERHEAD_BYTES 4U
#define YM_FILE_BYTES 2161U
#define YM_MAX_RETRIES 5U
#define YM_RX_TIMEOUT_MS 8000U
#define YM_TX_TIMEOUT_MS 500U

typedef enum
{
  WAIT_HEADER,
  WAIT_DATA,
  WAIT_SECOND_EOT,
  WAIT_END_HEADER
} ymodem_phase_t;

// 固定实验文件和单包缓存都放在静态 RAM，避免占用启动栈。
static uint8_t s_file[YM_FILE_BYTES];
static uint8_t s_packet[YM_LONG_BYTES + YM_OVERHEAD_BYTES];
static const char s_header[] = "watch_ymodem_probe.bin\0" "2161";

static uint8_t parse_upgrade_header(const uint8_t *data, uint16_t size,
                                    uint32_t *image_bytes, uint32_t *image_crc32)
{
  static const char name[] = "watch_app.bin";
  uint16_t index = 0U;
  uint32_t bytes = 0U;
  uint32_t crc = 0U;
  uint8_t digits = 0U;

  if ((data == NULL) || (image_bytes == NULL) || (image_crc32 == NULL) ||
      (size < (sizeof(name) + 3U)) || (memcmp(data, name, sizeof(name) - 1U) != 0) ||
      (data[sizeof(name) - 1U] != 0U))
  {
    return 0U;
  }
  index = (uint16_t)sizeof(name);
  while ((index < size) && isdigit((int)data[index]))
  {
    if (bytes > (UINT32_MAX - (uint32_t)(data[index] - (uint8_t)'0')) / 10U)
    {
      return 0U;
    }
    bytes = bytes * 10U + (uint32_t)(data[index] - (uint8_t)'0');
    index++;
    digits++;
  }
  if ((digits == 0U) || (index >= size) || (data[index] != (uint8_t)' '))
  {
    return 0U;
  }
  index++;
  digits = 0U;
  while ((index < size) && (data[index] != 0U) && (digits < 8U))
  {
    uint8_t value;
    if ((data[index] >= (uint8_t)'0') && (data[index] <= (uint8_t)'9'))
    {
      value = (uint8_t)(data[index] - (uint8_t)'0');
    }
    else if ((data[index] >= (uint8_t)'A') && (data[index] <= (uint8_t)'F'))
    {
      value = (uint8_t)(data[index] - (uint8_t)'A' + 10U);
    }
    else if ((data[index] >= (uint8_t)'a') && (data[index] <= (uint8_t)'f'))
    {
      value = (uint8_t)(data[index] - (uint8_t)'a' + 10U);
    }
    else
    {
      return 0U;
    }
    crc = (crc << 4) | value;
    index++;
    digits++;
  }
  if ((digits != 8U) || (index >= size) || (data[index] != 0U))
  {
    return 0U;
  }
  *image_bytes = bytes;
  *image_crc32 = crc;
  return 1U;
}

static uint16_t packet_crc16(const uint8_t *data, uint16_t size)
{
  uint16_t crc = 0U;
  uint16_t index;
  for (index = 0U; index < size; index++)
  {
    uint8_t bit;
    crc ^= (uint16_t)((uint16_t)data[index] << 8);
    for (bit = 0U; bit < 8U; bit++)
    {
      uint16_t polynomial = ((crc & 0x8000U) != 0U) ? 0x1021U : 0U;
      crc = (uint16_t)((crc << 1) ^ polynomial);
    }
  }
  return crc;
}

static HAL_StatusTypeDef send_reply(uint8_t first, uint8_t second)
{
  uint8_t reply[2] = { first, second };
  return HAL_UART_Transmit(&huart1, reply, (second == 0U) ? 1U : 2U, YM_TX_TIMEOUT_MS);
}

static uint8_t all_zero(const uint8_t *data, uint16_t size)
{
  uint16_t index;
  for (index = 0U; index < size; index++)
  {
    if (data[index] != 0U)
    {
      return 0U;
    }
  }
  return 1U;
}

static uint8_t file_matches(void)
{
  uint16_t index;
  for (index = 0U; index < YM_FILE_BYTES; index++)
  {
    if (s_file[index] != (uint8_t)(index * 37U + index / 256U))
    {
      return 0U;
    }
  }
  return 1U;
}

uint8_t boot_ymodem_receive(uint8_t upgrade)
{
  ymodem_phase_t phase = WAIT_HEADER;
  uint32_t file_bytes = YM_FILE_BYTES;
  uint32_t file_crc32 = 0U;
  uint32_t received_bytes = 0U;
  uint8_t expected = 1U;
  unsigned retries = 0U;
  unsigned rejected = 0U;
  unsigned duplicates = 0U;

  if (send_reply(YM_CRC_REQUEST, 0U) != HAL_OK)
  {
    return 0U;
  }

  while (retries < YM_MAX_RETRIES)
  {
    uint8_t marker;
    uint8_t reply = YM_NAK;
    uint8_t follow_up = 0U;
    uint8_t progressed = 0U;

    if (HAL_UART_Receive(&huart1, &marker, 1U, YM_RX_TIMEOUT_MS) != HAL_OK)
    {
      break;
    }
    if (marker == YM_CAN)
    {
      return 0U;
    }

    if ((marker == YM_SOH) || (marker == YM_STX))
    {
      uint16_t size = (marker == YM_SOH) ? YM_SHORT_BYTES : YM_LONG_BYTES;
      const uint8_t *data = &s_packet[2];
      uint16_t received_crc;

      // 包体接收中断后无法定位下一包的起点，本次会话终止。
      if (HAL_UART_Receive(&huart1, s_packet, size + YM_OVERHEAD_BYTES, YM_RX_TIMEOUT_MS) != HAL_OK)
      {
        break;
      }
      received_crc = (uint16_t)(((uint16_t)data[size] << 8) | data[size + 1U]);
      if (((unsigned)s_packet[0] + s_packet[1] == 255U) &&
          (packet_crc16(data, size) == received_crc))
      {
        if ((phase == WAIT_HEADER) && (s_packet[0] == 0U) && (size == YM_SHORT_BYTES) &&
            (((upgrade == 0U) && (memcmp(data, s_header, sizeof(s_header)) == 0)) ||
             ((upgrade != 0U) && (parse_upgrade_header(data, size, &file_bytes, &file_crc32) != 0U))))
        {
          if ((upgrade != 0U) && (bsp_upgrade_begin(file_bytes, file_crc32) == 0U))
          {
            break;
          }
          phase = WAIT_DATA;
          progressed = 1U;
          reply = YM_ACK;
          follow_up = YM_CRC_REQUEST;
        }
        else if ((phase == WAIT_DATA) && (s_packet[0] == expected) &&
                 (received_bytes < file_bytes))
        {
          uint32_t remaining = file_bytes - received_bytes;
          uint16_t count = (remaining < size) ? (uint16_t)remaining : size;
          if (upgrade != 0U)
          {
            if (bsp_upgrade_write(received_bytes, data, count) == 0U)
            {
              break;
            }
          }
          else
          {
            memcpy(&s_file[received_bytes], data, count);
          }
          received_bytes += count;
          expected++;
          progressed = 1U;
          reply = YM_ACK;
        }
        else if ((phase == WAIT_DATA) && (received_bytes != 0U) &&
                 (s_packet[0] == (uint8_t)(expected - 1U)))
        {
          // 上一包可能因 ACK 丢失而重发，文件写位置保持原值。
          duplicates++;
          reply = YM_ACK;
        }
        else if ((phase == WAIT_END_HEADER) && (s_packet[0] == 0U) &&
                 (size == YM_SHORT_BYTES) && (all_zero(data, size) != 0U))
        {
          char line[72];
          int length;
          if (upgrade != 0U)
          {
            if ((boot_app_vectors_valid(file_bytes) == 0U) ||
                (bsp_upgrade_commit() == 0U))
            {
              break;
            }
            length = snprintf(line, sizeof(line), "UPGRADE PASS %lu %08lX\r\n",
                              (unsigned long)received_bytes, (unsigned long)file_crc32);
          }
          else
          {
            length = snprintf(line, sizeof(line), "YMODEM %s %u %u %u\r\n",
                              (file_matches() != 0U) ? "PASS" : "BAD_DATA",
                              (unsigned)received_bytes, rejected, duplicates);
          }
          if ((length > 0) && ((unsigned)length < sizeof(line)) &&
              (send_reply(YM_ACK, 0U) == HAL_OK))
          {
            if (HAL_UART_Transmit(&huart1, (const uint8_t *)line, (uint16_t)length,
                                  YM_TX_TIMEOUT_MS) != HAL_OK)
            {
              (void)send_reply(YM_CAN, YM_CAN);
              return 0U;
            }
            // 阻塞发送返回成功时 USART 已完成最后一字节，RAM 测试仍留在恢复模式。
            return upgrade != 0U;
          }
          return 0U;
        }
      }
    }
    else if (marker == YM_EOT)
    {
      if ((phase == WAIT_DATA) && (received_bytes == file_bytes))
      {
        phase = WAIT_SECOND_EOT;
        progressed = 1U;
      }
      else if ((phase == WAIT_SECOND_EOT) || (phase == WAIT_END_HEADER))
      {
        progressed = (phase == WAIT_SECOND_EOT) ? 1U : 0U;
        phase = WAIT_END_HEADER;
        reply = YM_ACK;
        follow_up = YM_CRC_REQUEST;
      }
    }
    else
    {
      break;
    }

    if (progressed != 0U)
    {
      retries = 0U;
    }
    else
    {
      retries++;
      if (reply == YM_NAK)
      {
        rejected++;
      }
    }
    if (send_reply(reply, follow_up) != HAL_OK)
    {
      return 0U;
    }
  }
  (void)send_reply(YM_CAN, YM_CAN);
  return 0U;
}
