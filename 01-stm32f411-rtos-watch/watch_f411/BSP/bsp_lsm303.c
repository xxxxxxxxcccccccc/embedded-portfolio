/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_lsm303.h"
#include <stddef.h>

#define LSM303_MAG_ADDRESS 0x1EU
#define LSM303_MAG_ID 0x483433U
#define LSM303_MAG_CONFIG_A 0x00U
#define LSM303_MAG_CONFIG_B 0x01U
#define LSM303_MAG_MODE 0x02U
#define LSM303_MAG_OUTPUT 0x03U
#define LSM303_MAG_STATUS 0x09U
#define LSM303_MAG_ID_START 0x0AU

#define LSM303_MAG_CONFIG_15_HZ 0x10U
#define LSM303_MAG_GAIN_4_GAUSS 0x80U
#define LSM303_MAG_SINGLE 0x01U
#define LSM303_MAG_SLEEP 0x03U
#define LSM303_MAG_DATA_READY 0x01U
#define LSM303_MAG_MIN_COUNTS (-2048)
#define LSM303_MAG_MAX_COUNTS 2047

static int16_t signed_axis(const uint8_t *bytes)
{
  uint32_t word = ((uint32_t)bytes[0] << 8) | bytes[1];

  return (int16_t)((int32_t)(word ^ 0x8000U) - 32768);
}

static uint8_t axis_in_range(int16_t value)
{
  return (value >= LSM303_MAG_MIN_COUNTS) && (value <= LSM303_MAG_MAX_COUNTS);
}

bsp_lsm303_result_t bsp_lsm303_mag_initialize(const bsp_soft_i2c_t *bus, uint32_t *id)
{
  uint8_t bytes[3];
  uint8_t config[2];

  if ((id == NULL) || (bsp_soft_i2c_read_registers(bus, LSM303_MAG_ADDRESS, LSM303_MAG_ID_START,
                                                 bytes, sizeof(bytes)) == 0U))
  {
    return BSP_LSM303_IO_ERROR;
  }
  *id = ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
  if (*id != LSM303_MAG_ID)
  {
    return BSP_LSM303_ID_ERROR;
  }

  // 沿用参考手表的正常测量模式与量程，采样节奏改由单次转换命令控制。
  if ((bsp_soft_i2c_write_register(bus, LSM303_MAG_ADDRESS, LSM303_MAG_MODE, LSM303_MAG_SLEEP) == 0U) ||
      (bsp_soft_i2c_write_register(bus, LSM303_MAG_ADDRESS, LSM303_MAG_CONFIG_A, LSM303_MAG_CONFIG_15_HZ) == 0U) ||
      (bsp_soft_i2c_write_register(bus, LSM303_MAG_ADDRESS, LSM303_MAG_CONFIG_B,
                                   LSM303_MAG_GAIN_4_GAUSS) == 0U) ||
      (bsp_soft_i2c_read_registers(bus, LSM303_MAG_ADDRESS, LSM303_MAG_CONFIG_A, config, sizeof(config)) == 0U))
  {
    return BSP_LSM303_IO_ERROR;
  }

  return ((config[0] == LSM303_MAG_CONFIG_15_HZ) && (config[1] == LSM303_MAG_GAIN_4_GAUSS)) ?
         BSP_LSM303_OK : BSP_LSM303_CONFIG_ERROR;
}

bsp_lsm303_result_t bsp_lsm303_mag_trigger(const bsp_soft_i2c_t *bus)
{
  uint8_t previous[6];

  // 读完整组可释放可能残留的寄存器锁，确保后续就绪位属于新转换。
  if ((bsp_soft_i2c_read_registers(bus, LSM303_MAG_ADDRESS, LSM303_MAG_OUTPUT, previous, sizeof(previous)) == 0U) ||
      (bsp_soft_i2c_write_register(bus, LSM303_MAG_ADDRESS, LSM303_MAG_MODE, LSM303_MAG_SINGLE) == 0U))
  {
    return BSP_LSM303_IO_ERROR;
  }
  return BSP_LSM303_OK;
}

bsp_lsm303_result_t bsp_lsm303_mag_read(const bsp_soft_i2c_t *bus, bsp_lsm303_magnetic_t *sample)
{
  uint8_t status;
  uint8_t bytes[6];
  bsp_lsm303_magnetic_t value;

  if ((sample == NULL) ||
      (bsp_soft_i2c_read_registers(bus, LSM303_MAG_ADDRESS, LSM303_MAG_STATUS, &status, 1U) == 0U))
  {
    return BSP_LSM303_IO_ERROR;
  }
  if ((status & LSM303_MAG_DATA_READY) == 0U)
  {
    return BSP_LSM303_NOT_READY;
  }
  if (bsp_soft_i2c_read_registers(bus, LSM303_MAG_ADDRESS, LSM303_MAG_OUTPUT, bytes, sizeof(bytes)) == 0U)
  {
    return BSP_LSM303_IO_ERROR;
  }

  // 磁力计的寄存器排列为 X、Z、Y，公开样本按 X、Y、Z 表示。
  value.x = signed_axis(&bytes[0]);
  value.z = signed_axis(&bytes[2]);
  value.y = signed_axis(&bytes[4]);
  if ((axis_in_range(value.x) == 0U) || (axis_in_range(value.y) == 0U) ||
      (axis_in_range(value.z) == 0U))
  {
    return BSP_LSM303_RANGE_ERROR;
  }
  *sample = value;
  return BSP_LSM303_OK;
}
