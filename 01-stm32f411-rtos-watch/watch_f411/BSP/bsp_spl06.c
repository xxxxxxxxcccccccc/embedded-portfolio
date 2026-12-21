/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_spl06.h"
#include <stddef.h>

#define SPL06_ADDRESS 0x76U
#define SPL06_CHIP_ID 0x10U

#define SPL06_DATA_REGISTER 0x00U
#define SPL06_PRESSURE_CONFIG_REGISTER 0x06U
#define SPL06_TEMPERATURE_CONFIG_REGISTER 0x07U
#define SPL06_MEAS_REGISTER 0x08U
#define SPL06_CONFIG_REGISTER 0x09U
#define SPL06_ID_REGISTER 0x0DU
#define SPL06_COEF_REGISTER 0x10U

#define SPL06_BOOT_READY 0xC0U
#define SPL06_TEMPERATURE_READY 0x20U
#define SPL06_PRESSURE_READY 0x10U
#define SPL06_TRIGGER_PRESSURE 0x01U
#define SPL06_TRIGGER_TEMPERATURE 0x02U
#define SPL06_STANDBY 0x00U

#define SPL06_PRESSURE_2X 0x01U
#define SPL06_TEMPERATURE_MEMS_1X 0x80U
#define SPL06_PRESSURE_SCALE 1572864.0f
#define SPL06_TEMPERATURE_SCALE 524288.0f

static int32_t signed_field(uint32_t value, uint8_t bits)
{
  uint32_t sign_bit = 1UL << (bits - 1U);

  // 先移除二补数的符号偏移，避免把超范围的无符号值直接转成有符号数。
  return (int32_t)(value ^ sign_bit) - (int32_t)sign_bit;
}

static uint32_t read_be24(const uint8_t *bytes)
{
  return ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
}

static int16_t signed_be16(const uint8_t *bytes)
{
  uint32_t value = ((uint32_t)bytes[0] << 8) | bytes[1];

  return (int16_t)signed_field(value, 16U);
}

static bsp_spl06_result_t check_ready(const bsp_soft_i2c_t *bus, uint8_t mask)
{
  uint8_t status;

  if (bsp_soft_i2c_read_registers(bus, SPL06_ADDRESS, SPL06_MEAS_REGISTER, &status, 1U) == 0U)
  {
    return BSP_SPL06_IO_ERROR;
  }
  return (status & mask) == mask ? BSP_SPL06_OK : BSP_SPL06_NOT_READY;
}

bsp_spl06_result_t bsp_spl06_initialize(const bsp_soft_i2c_t *bus,
                                      bsp_spl06_calibration_t *calibration, uint8_t *chip_id)
{
  uint8_t coefficients[18];
  uint8_t config[2];
  bsp_spl06_result_t result;

  if ((calibration == NULL) || (chip_id == NULL) ||
      (bsp_soft_i2c_read_registers(bus, SPL06_ADDRESS, SPL06_ID_REGISTER, chip_id, 1U) == 0U))
  {
    return BSP_SPL06_IO_ERROR;
  }
  if (*chip_id != SPL06_CHIP_ID)
  {
    return BSP_SPL06_ID_ERROR;
  }
  result = check_ready(bus, SPL06_BOOT_READY);
  if (result != BSP_SPL06_OK)
  {
    return result;
  }
  // MCU 复位后传感器可能仍带电，先退出之前的测量模式再写配置。
  if ((bsp_soft_i2c_write_register(bus, SPL06_ADDRESS, SPL06_MEAS_REGISTER, SPL06_STANDBY) == 0U) ||
      (bsp_soft_i2c_write_register(bus, SPL06_ADDRESS, SPL06_PRESSURE_CONFIG_REGISTER, SPL06_PRESSURE_2X) == 0U) ||
      (bsp_soft_i2c_write_register(bus, SPL06_ADDRESS, SPL06_TEMPERATURE_CONFIG_REGISTER,
                                   SPL06_TEMPERATURE_MEMS_1X) == 0U) ||
      (bsp_soft_i2c_write_register(bus, SPL06_ADDRESS, SPL06_CONFIG_REGISTER, 0U) == 0U) ||
      (bsp_soft_i2c_read_registers(bus, SPL06_ADDRESS, SPL06_PRESSURE_CONFIG_REGISTER, config, sizeof(config)) == 0U) ||
      (bsp_soft_i2c_read_registers(bus, SPL06_ADDRESS, SPL06_COEF_REGISTER, coefficients, sizeof(coefficients)) == 0U))
  {
    return BSP_SPL06_IO_ERROR;
  }
  if ((config[0] != SPL06_PRESSURE_2X) || (config[1] != SPL06_TEMPERATURE_MEMS_1X))
  {
    return BSP_SPL06_CONFIG_ERROR;
  }

  // 气压公式只用后七项系数。两个 20 位系数共用中间字节。
  calibration->c00 = signed_field(read_be24(&coefficients[3]) >> 4, 20U);
  calibration->c10 = signed_field(read_be24(&coefficients[5]) & 0xFFFFFU, 20U);
  calibration->c01 = signed_be16(&coefficients[8]);
  calibration->c11 = signed_be16(&coefficients[10]);
  calibration->c20 = signed_be16(&coefficients[12]);
  calibration->c21 = signed_be16(&coefficients[14]);
  calibration->c30 = signed_be16(&coefficients[16]);
  return BSP_SPL06_OK;
}

bsp_spl06_result_t bsp_spl06_start_temperature(const bsp_soft_i2c_t *bus)
{
  uint8_t previous[6];

  // 读走上轮可能残留的结果，清除旧就绪位，为本轮重新建立温度和气压配对。
  if ((bsp_soft_i2c_read_registers(bus, SPL06_ADDRESS, SPL06_DATA_REGISTER, previous, sizeof(previous)) == 0U) ||
      (bsp_soft_i2c_write_register(bus, SPL06_ADDRESS, SPL06_MEAS_REGISTER, SPL06_TRIGGER_TEMPERATURE) == 0U))
  {
    return BSP_SPL06_IO_ERROR;
  }
  return BSP_SPL06_OK;
}

bsp_spl06_result_t bsp_spl06_start_pressure(const bsp_soft_i2c_t *bus)
{
  bsp_spl06_result_t result = check_ready(bus, SPL06_TEMPERATURE_READY);

  if (result != BSP_SPL06_OK)
  {
    return result;
  }
  return bsp_soft_i2c_write_register(bus, SPL06_ADDRESS, SPL06_MEAS_REGISTER, SPL06_TRIGGER_PRESSURE) ?
         BSP_SPL06_OK : BSP_SPL06_IO_ERROR;
}

bsp_spl06_result_t bsp_spl06_read_pressure(const bsp_soft_i2c_t *bus,
                                         const bsp_spl06_calibration_t *calibration,
                                         uint32_t *pressure_pa)
{
  uint8_t data[6];
  bsp_spl06_result_t result;
  float pressure_scaled;
  float temperature_scaled;
  float pressure;

  if ((calibration == NULL) || (pressure_pa == NULL))
  {
    return BSP_SPL06_IO_ERROR;
  }
  result = check_ready(bus, SPL06_TEMPERATURE_READY | SPL06_PRESSURE_READY);
  if (result != BSP_SPL06_OK)
  {
    return result;
  }
  if (bsp_soft_i2c_read_registers(bus, SPL06_ADDRESS, SPL06_DATA_REGISTER, data, sizeof(data)) == 0U)
  {
    return BSP_SPL06_IO_ERROR;
  }

  // 芯片输出有符号 24 位 ADC 结果。缩放因子要与所选过采样倍率配套。
  pressure_scaled = (float)signed_field(read_be24(&data[0]), 24U) / SPL06_PRESSURE_SCALE;
  temperature_scaled = (float)signed_field(read_be24(&data[3]), 24U) / SPL06_TEMPERATURE_SCALE;
  pressure = calibration->c00 +
             pressure_scaled * (calibration->c10 + pressure_scaled *
                               (calibration->c20 + pressure_scaled * calibration->c30)) +
             temperature_scaled * (calibration->c01 + pressure_scaled *
                                  (calibration->c11 + pressure_scaled * calibration->c21));

  // 在转无符号整数前，检查结果处于器件额定气压量程。
  if (!((pressure >= 30000.0f) && (pressure <= 110000.0f)))
  {
    return BSP_SPL06_RANGE_ERROR;
  }
  *pressure_pa = (uint32_t)(pressure + 0.5f);
  return BSP_SPL06_OK;
}
