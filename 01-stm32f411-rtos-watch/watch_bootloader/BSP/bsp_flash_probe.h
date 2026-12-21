/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_FLASH_PROBE_H
#define WATCH_BSP_FLASH_PROBE_H

typedef enum
{
  FLASH_PROBE_REFUSED,
  FLASH_PROBE_SEEDED,
  FLASH_PROBE_PASS,
  FLASH_PROBE_UNLOCK_FAILED,
  FLASH_PROBE_ERASE_FAILED,
  FLASH_PROBE_NOT_BLANK,
  FLASH_PROBE_WRITE_FAILED,
  FLASH_PROBE_LOCK_FAILED,
  FLASH_PROBE_VERIFY_FAILED
} flash_probe_result_t;

flash_probe_result_t bsp_flash_probe_read(void);
flash_probe_result_t bsp_flash_probe_program(void);

#endif
