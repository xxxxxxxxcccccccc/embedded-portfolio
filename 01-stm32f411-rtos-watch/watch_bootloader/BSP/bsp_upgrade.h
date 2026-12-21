/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_UPGRADE_H
#define WATCH_BSP_UPGRADE_H

#include <stdint.h>

#define UPGRADE_STATE_ADDRESS 0x08008000UL
#define UPGRADE_APP_BASE 0x0800C000UL
#define UPGRADE_APP_LIMIT 0x08080000UL
#define UPGRADE_APP_MAX_BYTES (UPGRADE_APP_LIMIT - UPGRADE_APP_BASE)

// 启动时读取并清除一次性请求，不初始化或重设备份域。
uint8_t bsp_upgrade_take_request(void);
uint8_t bsp_upgrade_begin(uint32_t image_bytes, uint32_t image_crc32);
uint8_t bsp_upgrade_write(uint32_t offset, const uint8_t *data, uint16_t length);
uint8_t bsp_upgrade_commit(void);
uint8_t bsp_upgrade_can_boot(void);
uint32_t bsp_upgrade_image_bytes(void);

#endif
