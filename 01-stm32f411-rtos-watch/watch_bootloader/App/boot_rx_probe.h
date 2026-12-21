/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BOOT_RX_PROBE_H
#define WATCH_BOOT_RX_PROBE_H

#include <stdint.h>

typedef enum
{
  BOOT_RX_IDLE,
  BOOT_RX_RECEIVING,
  BOOT_RX_COMPLETE,
  BOOT_RX_TIMEOUT,
  BOOT_RX_BAD_CRC,
  BOOT_RX_UART_ERROR
} boot_rx_status_t;

extern volatile boot_rx_status_t g_boot_rx_status;
extern volatile uint32_t g_boot_rx_bytes;
extern volatile uint32_t g_boot_rx_crc32;

// 只在上电时检查一次菜单请求，手动恢复不设等待期限。
void boot_rx_probe_start(void);

// 仅在 Bootloader 等待恢复时调用，由主线程独占 USART1。
void boot_rx_probe_poll(void);

#endif
