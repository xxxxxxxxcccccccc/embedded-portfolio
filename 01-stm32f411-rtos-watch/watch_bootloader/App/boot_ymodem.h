/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BOOT_YMODEM_H
#define WATCH_BOOT_YMODEM_H

#include <stdint.h>

// 传输期间独占 USART1。仅正式升级已提交且成功回包发完时返回 1。
uint8_t boot_ymodem_receive(uint8_t upgrade);

#endif
