/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_flash_probe.h"
#include "stm32f4xx_hal.h"

#define PROBE_SECTOR_START 0x0800C000UL
#define PROBE_SECTOR_END   0x08010000UL
#define PROBE_ADDRESS      0x0800C100UL
#define PROBE_BYTES        16U

static const uint8_t s_seed[PROBE_BYTES] = "LAB31-ERASE-SEED";
static const uint8_t s_written[PROBE_BYTES] = "LAB31-FLASH-PASS";

static uint8_t flash_matches(const uint8_t *expected)
{
  const volatile uint8_t *flash = (const volatile uint8_t *)PROBE_ADDRESS;
  uint32_t i;
  for (i = 0U; i < PROBE_BYTES; i++)
  {
    if (flash[i] != expected[i])
    {
      return 0U;
    }
  }
  return 1U;
}

flash_probe_result_t bsp_flash_probe_read(void)
{
  const volatile uint32_t *vectors = (const volatile uint32_t *)PROBE_SECTOR_START;

  // 只有实验下载包才同时具有空白向量和预置标记。
  if ((vectors[0] != UINT32_MAX) || (vectors[1] != UINT32_MAX))
  {
    return FLASH_PROBE_REFUSED;
  }
  if (flash_matches(s_seed) != 0U)
  {
    return FLASH_PROBE_SEEDED;
  }
  if (flash_matches(s_written) != 0U)
  {
    return FLASH_PROBE_PASS;
  }
  return FLASH_PROBE_REFUSED;
}

static flash_probe_result_t erase_and_write(void)
{
  FLASH_EraseInitTypeDef erase = {0};
  uint32_t sector_error;
  uint32_t address;

  // MCU 由板载 3V3 供电，擦除范围固定为一个扇区。
  erase.TypeErase = FLASH_TYPEERASE_SECTORS;
  erase.Sector = FLASH_SECTOR_3;
  erase.NbSectors = 1U;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  if (HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK)
  {
    return FLASH_PROBE_ERASE_FAILED;
  }
  for (address = PROBE_SECTOR_START; address < PROBE_SECTOR_END; address += sizeof(uint32_t))
  {
    if (*(const volatile uint32_t *)address != UINT32_MAX)
    {
      return FLASH_PROBE_NOT_BLANK;
    }
  }

  // 实验只写 16 字节，用字节编程直接对应待核对的数据。
  for (address = 0U; address < PROBE_BYTES; address++)
  {
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, PROBE_ADDRESS + address,
                          s_written[address]) != HAL_OK)
    {
      return FLASH_PROBE_WRITE_FAILED;
    }
  }
  return FLASH_PROBE_PASS;
}

flash_probe_result_t bsp_flash_probe_program(void)
{
  flash_probe_result_t result;
  if (bsp_flash_probe_read() != FLASH_PROBE_SEEDED)
  {
    return FLASH_PROBE_REFUSED;
  }
  if (HAL_FLASH_Unlock() != HAL_OK)
  {
    return FLASH_PROBE_UNLOCK_FAILED;
  }
  result = erase_and_write();
  if (HAL_FLASH_Lock() != HAL_OK)
  {
    return FLASH_PROBE_LOCK_FAILED;
  }
  // 擦空检查可能已把标记地址读进数据缓存。
  FLASH_FlushCaches();
  if ((result == FLASH_PROBE_PASS) && (bsp_flash_probe_read() != FLASH_PROBE_PASS))
  {
    return FLASH_PROBE_VERIFY_FAILED;
  }
  return result;
}
