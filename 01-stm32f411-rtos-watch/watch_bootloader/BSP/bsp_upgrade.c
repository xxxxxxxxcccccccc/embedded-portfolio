/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_upgrade.h"
#include "../../boot_request.h"
#include "stm32f4xx_hal.h"

#define UPGRADE_MAGIC 0x55504732UL
#define UPGRADE_COMMITTED 0x434F4D32UL

typedef struct
{
  uint32_t magic;
  uint32_t image_bytes;
  uint32_t crc32;
  uint32_t committed;
} upgrade_record_t;

static const volatile upgrade_record_t *const s_state =
  (const volatile upgrade_record_t *)UPGRADE_STATE_ADDRESS;

// 仅当本次会话完成状态记录和擦除后，才开放顺序写入。
static uint8_t s_writable;
static uint32_t s_written_bytes;
static uint32_t s_image_bytes;
static uint32_t s_image_crc32;

uint8_t bsp_upgrade_take_request(void)
{
  if ((RCC->BDCR & RCC_BDCR_RTCEN) == 0U || RTC->BKP2R != WATCH_BOOT_REQUEST_MAGIC)
  {
    return 0U;
  }
  // 先消费再判定复位来源，旧请求不能在未来某次复位时再次生效。
  HAL_PWR_EnableBkUpAccess();
  RTC->BKP2R = 0U;
  return RTC->BKP2R == 0U && (RCC->CSR & RCC_CSR_SFTRSTF) != 0U;
}

static uint8_t image_bytes_valid(uint32_t image_bytes)
{
  return (image_bytes >= 8U) && (image_bytes <= UPGRADE_APP_MAX_BYTES);
}

static uint8_t record_matches(uint32_t committed)
{
  return (s_state->magic == UPGRADE_MAGIC) &&
         (image_bytes_valid(s_state->image_bytes) != 0U) &&
         ((committed != UINT32_MAX) ||
          ((s_state->image_bytes == s_image_bytes) && (s_state->crc32 == s_image_crc32))) &&
         (s_state->committed == committed);
}

static uint32_t image_crc32(uint32_t image_bytes)
{
  const volatile uint8_t *app = (const volatile uint8_t *)UPGRADE_APP_BASE;
  uint32_t crc = UINT32_MAX;
  uint32_t index;

  for (index = 0U; index < image_bytes; index++)
  {
    uint8_t bit;
    crc ^= app[index];
    for (bit = 0U; bit < 8U; bit++)
    {
      crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320UL : 0U);
    }
  }
  return crc ^ UINT32_MAX;
}

static uint8_t erase_sectors(uint32_t first, uint32_t count)
{
  FLASH_EraseInitTypeDef erase = {0};
  uint32_t sector_error;
  erase.TypeErase = FLASH_TYPEERASE_SECTORS;
  erase.Sector = first;
  erase.NbSectors = count;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  return HAL_FLASHEx_Erase(&erase, &sector_error) == HAL_OK;
}

static uint8_t write_word(uint32_t address, uint32_t word)
{
  return HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address, word) == HAL_OK;
}

static uint8_t save_pending(void)
{
  if ((erase_sectors(FLASH_SECTOR_2, 1U) == 0U) ||
      (write_word(UPGRADE_STATE_ADDRESS, UPGRADE_MAGIC) == 0U) ||
      (write_word(UPGRADE_STATE_ADDRESS + 4U, s_image_bytes) == 0U) ||
      (write_word(UPGRADE_STATE_ADDRESS + 8U, s_image_crc32) == 0U))
  {
    return 0U;
  }
  FLASH_FlushCaches();
  return record_matches(UINT32_MAX);
}

uint8_t bsp_upgrade_begin(uint32_t image_bytes, uint32_t image_crc32_value)
{
  uint8_t ready;
  s_writable = 0U;
  s_written_bytes = 0U;
  s_image_bytes = image_bytes;
  s_image_crc32 = image_crc32_value;
  if (image_bytes_valid(image_bytes) == 0U)
  {
    return 0U;
  }
  if (HAL_FLASH_Unlock() != HAL_OK)
  {
    return 0U;
  }
  // 状态写入并读回后才擦除 APP，避免复位时误启动半成品。
  ready = (save_pending() != 0U) && (erase_sectors(FLASH_SECTOR_3, 5U) != 0U);
  if (HAL_FLASH_Lock() != HAL_OK)
  {
    return 0U;
  }
  s_writable = ready;
  return ready;
}

uint8_t bsp_upgrade_write(uint32_t offset, const uint8_t *data, uint16_t length)
{
  uint32_t address;
  const volatile uint8_t *flash;
  uint32_t index;
  uint8_t success = 1U;

  if ((s_writable == 0U) || (offset != s_written_bytes) ||
      (offset >= s_image_bytes) || (data == NULL) || (length == 0U) ||
      ((offset & 3U) != 0U) || (length > s_image_bytes - offset) ||
      (((length & 3U) != 0U) && (length != s_image_bytes - offset)))
  {
    return 0U;
  }
  if (HAL_FLASH_Unlock() != HAL_OK)
  {
    s_writable = 0U;
    return 0U;
  }
  address = UPGRADE_APP_BASE + offset;
  flash = (const volatile uint8_t *)address;
  for (index = 0U; index < length; index += 4U)
  {
    uint16_t bytes_left = length - (uint16_t)index;
    uint32_t word = 0U;
    uint16_t byte_index;
    // 最后一个字的剩余字节保持擦除值，整镜像校验只覆盖有效数据。
    for (byte_index = 0U; byte_index < 4U; byte_index++)
    {
      uint32_t value = (byte_index < bytes_left) ? data[index + byte_index] : 0xFFU;
      word |= value << (byte_index * 8U);
    }
    if (write_word(address + index, word) == 0U)
    {
      success = 0U;
      break;
    }
  }
  if (HAL_FLASH_Lock() != HAL_OK)
  {
    success = 0U;
  }
  FLASH_FlushCaches();
  for (index = 0U; (success != 0U) && (index < length); index++)
  {
    success = flash[index] == data[index];
  }
  if (success == 0U)
  {
    s_writable = 0U;
    return 0U;
  }
  s_written_bytes += length;
  return 1U;
}

uint8_t bsp_upgrade_commit(void)
{
  uint8_t complete;
  if ((s_writable == 0U) || (s_written_bytes != s_image_bytes))
  {
    return 0U;
  }
  s_writable = 0U;
  if ((record_matches(UINT32_MAX) == 0U) ||
      (image_crc32(s_image_bytes) != s_image_crc32) ||
      (HAL_FLASH_Unlock() != HAL_OK))
  {
    return 0U;
  }

  // 完成字是本次升级的最后一次编程，只有完整镜像才能走到这里。
  complete = write_word(UPGRADE_STATE_ADDRESS + 12U, UPGRADE_COMMITTED);
  if (HAL_FLASH_Lock() != HAL_OK)
  {
    complete = 0U;
  }
  FLASH_FlushCaches();
  return (complete != 0U) && (record_matches(UPGRADE_COMMITTED) != 0U);
}

uint8_t bsp_upgrade_can_boot(void)
{
  return (record_matches(UPGRADE_COMMITTED) != 0U) &&
         (image_crc32(s_state->image_bytes) == s_state->crc32);
}

uint32_t bsp_upgrade_image_bytes(void)
{
  return (record_matches(UPGRADE_COMMITTED) != 0U) ? s_state->image_bytes : 0U;
}
