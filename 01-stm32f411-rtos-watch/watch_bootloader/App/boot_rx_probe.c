/* SPDX-License-Identifier: GPL-3.0-only */
#include "boot_rx_probe.h"
#include "boot_ymodem.h"
#include "boot_app.h"
#include "bsp_upgrade.h"
#include "main.h"
#include "bsp_flash_probe.h"
#include "usart.h"
#include <stdio.h>

#define MENU_WAIT_MS 60000U
#define PROBE_BYTES 256U
#define PROBE_EXPECTED_CRC 0x29058C73UL
#define PROBE_COMMAND_WAIT_MS 50U
#define PROBE_REPLY_TIMEOUT_MS 500U
#define PROBE_FILE_TIMEOUT_MS 5000U

volatile boot_rx_status_t g_boot_rx_status;
volatile uint32_t g_boot_rx_bytes;
volatile uint32_t g_boot_rx_crc32;

// 文件收进 RAM，固定容量避免接收长度影响栈和 Flash。
static uint8_t s_payload[PROBE_BYTES];
static const uint8_t s_ready[] = "BOOTRX READY 256\r\n";

static uint32_t probe_crc32(const uint8_t *bytes, uint32_t count)
{
  uint32_t crc = 0xFFFFFFFFUL;
  uint32_t i;

  for (i = 0U; i < count; i++)
  {
    uint8_t bit;

    crc ^= (uint32_t)bytes[i];
    for (bit = 0U; bit < 8U; bit++)
    {
      crc = (crc >> 1) ^ ((crc & 1UL) ? 0xEDB88320UL : 0UL);
    }
  }
  return crc ^ 0xFFFFFFFFUL;
}

static void report_result(void)
{
  char line[48];
  int len = snprintf(line, sizeof(line), "BOOTRX RESULT %lu %08lX %u\r\n",
                     (unsigned long)g_boot_rx_bytes, (unsigned long)g_boot_rx_crc32,
                     (unsigned)g_boot_rx_status);

  if ((len <= 0) || ((unsigned)len >= sizeof(line)) ||
      (HAL_UART_Transmit(&huart1, (const uint8_t *)line, (uint16_t)len, PROBE_REPLY_TIMEOUT_MS) != HAL_OK))
  {
    g_boot_rx_status = BOOT_RX_UART_ERROR;
  }
}

static void report_flash_result(flash_probe_result_t result)
{
  char line[48];
  int length;

  if (result == FLASH_PROBE_SEEDED)
  {
    length = snprintf(line, sizeof(line), "FLASH SEEDED 0800C100 16\r\n");
  }
  else if (result == FLASH_PROBE_PASS)
  {
    length = snprintf(line, sizeof(line), "FLASH PASS 0800C100 16\r\n");
  }
  else
  {
    length = snprintf(line, sizeof(line), "FLASH ERROR %u\r\n", (unsigned)result);
  }
  if ((length > 0) && ((unsigned)length < sizeof(line)) &&
      (HAL_UART_Transmit(&huart1, (const uint8_t *)line, (uint16_t)length,
                         PROBE_REPLY_TIMEOUT_MS) != HAL_OK))
  {
    g_boot_rx_status = BOOT_RX_UART_ERROR;
  }
}

static uint8_t s_menu_wait;
static uint32_t s_menu_start_ms;

void boot_rx_probe_start(void)
{
  uint8_t requested = bsp_upgrade_take_request();

  if (requested != 0U && HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) != GPIO_PIN_RESET)
  {
    s_menu_start_ms = HAL_GetTick();
    s_menu_wait = 1U;
    return;
  }
  boot_app_try_start();
}

void boot_rx_probe_poll(void)
{
  uint8_t command;
  HAL_StatusTypeDef status;

  if (s_menu_wait && HAL_GetTick() - s_menu_start_ms >= MENU_WAIT_MS)
  {
    s_menu_wait = 0U;
    boot_app_try_start();
    return;
  }
  status = HAL_UART_Receive(&huart1, &command, 1U, PROBE_COMMAND_WAIT_MS);

  if (status != HAL_OK)
  {
    if (status != HAL_TIMEOUT)
    {
      g_boot_rx_status = BOOT_RX_UART_ERROR;
    }
    return;
  }
  if (s_menu_wait)
  {
    // 只在等待正式升级命令时计时。进入传输后即使失败也留在恢复模式。
    if (command != (uint8_t)'V') return;
    s_menu_wait = 0U;
  }
  if (command == (uint8_t)'R')
  {
    report_flash_result(bsp_flash_probe_read());
    return;
  }
  if (command == (uint8_t)'F')
  {
    report_flash_result(bsp_flash_probe_program());
    return;
  }
  if ((command == (uint8_t)'Y') || (command == (uint8_t)'V'))
  {
    if (boot_ymodem_receive(command == (uint8_t)'V') != 0U)
    {
      // 保持 PA3 供电，复用上电时的按键、镜像检查和外设交接。
      boot_app_try_start();
    }
    return;
  }
  if (command != (uint8_t)'T')
  {
    return;
  }

  g_boot_rx_bytes = 0U;
  g_boot_rx_crc32 = 0U;
  g_boot_rx_status = BOOT_RX_RECEIVING;
  if (HAL_UART_Transmit(&huart1, s_ready, sizeof(s_ready) - 1U, PROBE_REPLY_TIMEOUT_MS) != HAL_OK)
  {
    g_boot_rx_status = BOOT_RX_UART_ERROR;
    return;
  }

  status = HAL_UART_Receive(&huart1, s_payload, sizeof(s_payload), PROBE_FILE_TIMEOUT_MS);
  g_boot_rx_bytes = PROBE_BYTES - huart1.RxXferCount;
  if (status == HAL_OK)
  {
    g_boot_rx_crc32 = probe_crc32(s_payload, PROBE_BYTES);
    g_boot_rx_status = (g_boot_rx_crc32 == PROBE_EXPECTED_CRC) ? BOOT_RX_COMPLETE : BOOT_RX_BAD_CRC;
  }
  else
  {
    g_boot_rx_status = (status == HAL_TIMEOUT) ? BOOT_RX_TIMEOUT : BOOT_RX_UART_ERROR;
  }
  report_result();
}
