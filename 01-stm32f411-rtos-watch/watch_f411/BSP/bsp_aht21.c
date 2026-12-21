/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_aht21.h"
#include <stddef.h>

#define AHT21_ADDRESS 0x38U
#define AHT21_STATUS_BUSY 0x80U
#define AHT21_STATUS_CALIBRATED 0x18U
#define AHT21_FRAME_BYTES 7U
#define AHT21_FRACTION_BITS 20U

static uint8_t read_status(const bsp_soft_i2c_t *bus, uint8_t *status)
{
  // 0x71 是 0x38 的线上读地址。读状态直接发读地址即可。
  return bsp_soft_i2c_read(bus, AHT21_ADDRESS, status, 1U);
}

static uint8_t restore_calibration_register(const bsp_soft_i2c_t *bus, uint8_t reg)
{
  uint8_t command[] = {reg, 0U, 0U};
  uint8_t response[3];

  // 按奥松例程读取芯片原有校准字节，再写回对应寄存器。
  if (bsp_soft_i2c_write(bus, AHT21_ADDRESS, command, sizeof(command)) == 0U)
  {
    return 0U;
  }
  HAL_Delay(5U);
  if (bsp_soft_i2c_read(bus, AHT21_ADDRESS, response, sizeof(response)) == 0U)
  {
    return 0U;
  }
  HAL_Delay(10U);
  command[0] = (uint8_t)(0xB0U | reg);
  command[1] = response[1];
  command[2] = response[2];
  return bsp_soft_i2c_write(bus, AHT21_ADDRESS, command, sizeof(command));
}

static uint8_t frame_crc(const uint8_t *bytes)
{
  uint8_t crc = 0xFFU;
  uint8_t index;

  for (index = 0U; index < AHT21_FRAME_BYTES - 1U; index++)
  {
    uint8_t bit;

    crc ^= bytes[index];
    for (bit = 0U; bit < 8U; bit++)
    {
      crc = (uint8_t)((crc << 1) ^ ((crc & 0x80U) != 0U ? 0x31U : 0U));
    }
  }
  return crc;
}

bsp_aht21_result_t bsp_aht21_initialize(const bsp_soft_i2c_t *bus)
{
  uint8_t status;

  if (read_status(bus, &status) == 0U)
  {
    return BSP_AHT21_IO_ERROR;
  }
  if ((status & AHT21_STATUS_BUSY) != 0U)
  {
    return BSP_AHT21_BUSY;
  }
  if ((status & AHT21_STATUS_CALIBRATED) != AHT21_STATUS_CALIBRATED)
  {
    if ((restore_calibration_register(bus, 0x1BU) == 0U) ||
        (restore_calibration_register(bus, 0x1CU) == 0U) ||
        (restore_calibration_register(bus, 0x1EU) == 0U))
    {
      return BSP_AHT21_IO_ERROR;
    }
    HAL_Delay(10U);
    if (read_status(bus, &status) == 0U)
    {
      return BSP_AHT21_IO_ERROR;
    }
  }
  if ((status & AHT21_STATUS_BUSY) != 0U)
  {
    return BSP_AHT21_BUSY;
  }
  return ((status & AHT21_STATUS_CALIBRATED) == AHT21_STATUS_CALIBRATED) ?
         BSP_AHT21_OK : BSP_AHT21_CALIBRATION_ERROR;
}

bsp_aht21_result_t bsp_aht21_trigger(const bsp_soft_i2c_t *bus)
{
  static const uint8_t command[] = {0xACU, 0x33U, 0x00U};

  return bsp_soft_i2c_write(bus, AHT21_ADDRESS, command, sizeof(command)) ?
         BSP_AHT21_OK : BSP_AHT21_IO_ERROR;
}

bsp_aht21_result_t bsp_aht21_read_sample(const bsp_soft_i2c_t *bus, bsp_aht21_sample_t *sample)
{
  uint8_t frame[AHT21_FRAME_BYTES];
  uint8_t status;
  uint32_t humidity_raw;
  uint32_t temperature_raw;
  const uint32_t rounding = 1UL << (AHT21_FRACTION_BITS - 1U);

  if ((sample == NULL) || (read_status(bus, &status) == 0U))
  {
    return BSP_AHT21_IO_ERROR;
  }
  if ((status & AHT21_STATUS_BUSY) != 0U)
  {
    return BSP_AHT21_BUSY;
  }
  if (bsp_soft_i2c_read(bus, AHT21_ADDRESS, frame, sizeof(frame)) == 0U)
  {
    return BSP_AHT21_IO_ERROR;
  }
  if ((frame[0] & AHT21_STATUS_BUSY) != 0U)
  {
    return BSP_AHT21_BUSY;
  }
  if (frame_crc(frame) != frame[AHT21_FRAME_BYTES - 1U])
  {
    return BSP_AHT21_CRC_ERROR;
  }
  if ((frame[0] & AHT21_STATUS_CALIBRATED) != AHT21_STATUS_CALIBRATED)
  {
    return BSP_AHT21_CALIBRATION_ERROR;
  }

  // 第四字节的高半字节属于湿度，低半字节属于温度。
  humidity_raw = ((uint32_t)frame[1] << 12) | ((uint32_t)frame[2] << 4) | ((uint32_t)frame[3] >> 4);
  temperature_raw = ((uint32_t)(frame[3] & 0x0FU) << 16) | ((uint32_t)frame[4] << 8) | frame[5];
  sample->humidity_x10 = (uint16_t)((humidity_raw * 1000U + rounding) >> AHT21_FRACTION_BITS);
  sample->temperature_x10 = (int16_t)((int32_t)((temperature_raw * 2000U + rounding) >>
                                                AHT21_FRACTION_BITS) - 500);
  return BSP_AHT21_OK;
}
