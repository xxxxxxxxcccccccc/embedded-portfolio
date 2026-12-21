/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_EEPROM_H
#define WATCH_BSP_EEPROM_H

#include <stdint.h>

#define BSP_EEPROM_PAGE_SIZE 16U

// 调用方独占 EEPROM 总线，页地址须按 16 字节对齐。
uint8_t bsp_eeprom_init(void);
uint8_t bsp_eeprom_read_page(uint8_t address, uint8_t page[BSP_EEPROM_PAGE_SIZE]);
uint8_t bsp_eeprom_write_page(uint8_t address, const uint8_t page[BSP_EEPROM_PAGE_SIZE]);

#endif
