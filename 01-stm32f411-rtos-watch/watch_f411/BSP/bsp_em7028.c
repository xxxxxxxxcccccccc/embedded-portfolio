/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_em7028.h"
#include <stddef.h>

#define EM7028_I2C_ADDRESS 0x24U
#define EM7028_ID_REGISTER 0x00U
#define EM7028_EXPECTED_ID 0x36U
#define EM7028_CONFIG_REGISTER 0x01U
#define EM7028_HRS1_CONTROL_REGISTER 0x0DU
#define EM7028_INTERRUPT_CONTROL_REGISTER 0x0EU
#define EM7028_HRS1_DATA_LOW_REGISTER 0x28U
#define EM7028_HRS1_DATA_HIGH_REGISTER 0x29U

#define EM7028_HRS1_ENABLE 0x08U
// HRS1 量程档 8、16 位。频率字段为 0，数据更新间隔以上板结果为准。
#define EM7028_HRS1_CONTROL_VALUE 0x47U
#define EM7028_READ_RETRY_LIMIT 2U

volatile uint32_t g_em7028_probe_status;
volatile uint32_t g_em7028_id;

void bsp_em7028_probe(const bsp_soft_i2c_t *bus)
{
  uint8_t id;

  g_em7028_probe_status = BSP_EM7028_NOT_RUN;
  g_em7028_id = 0U;

  if (bus == NULL)
  {
    g_em7028_probe_status = BSP_EM7028_TIMEBASE_ERROR;
    return;
  }
  if (bsp_soft_i2c_read_registers(bus, EM7028_I2C_ADDRESS,
                                  EM7028_ID_REGISTER, &id, 1U) == 0U)
  {
    g_em7028_probe_status = BSP_EM7028_BUS_ERROR;
    return;
  }
  g_em7028_id = id;
  g_em7028_probe_status = (id == EM7028_EXPECTED_ID) ? BSP_EM7028_ID_MATCH : BSP_EM7028_ID_MISMATCH;
}

uint8_t bsp_em7028_stop_sampling(const bsp_soft_i2c_t *bus)
{
  return bus != NULL && bsp_soft_i2c_write_register(bus, EM7028_I2C_ADDRESS,
                                                    EM7028_CONFIG_REGISTER, 0U);
}

uint8_t bsp_em7028_start_sampling(const bsp_soft_i2c_t *bus)
{
  if ((bus == NULL) || (g_em7028_probe_status != BSP_EM7028_ID_MATCH))
  {
    return 0U;
  }

  // 先停转换，再配置 HRS1 和关闭中断，最后启动转换。
  return bsp_em7028_stop_sampling(bus) &&
         bsp_soft_i2c_write_register(bus, EM7028_I2C_ADDRESS,
                                     EM7028_HRS1_CONTROL_REGISTER, EM7028_HRS1_CONTROL_VALUE) &&
         bsp_soft_i2c_write_register(bus, EM7028_I2C_ADDRESS,
                                     EM7028_INTERRUPT_CONTROL_REGISTER, 0U) &&
         bsp_soft_i2c_write_register(bus, EM7028_I2C_ADDRESS,
                                     EM7028_CONFIG_REGISTER, EM7028_HRS1_ENABLE);
}

uint8_t bsp_em7028_read_raw(const bsp_soft_i2c_t *bus, uint16_t *raw)
{
  uint8_t attempt;
  uint8_t high_before;
  uint8_t low;
  uint8_t high_after;

  if ((bus == NULL) || (raw == NULL))
  {
    return 0U;
  }

  // 芯片刷新恰好跨越 256 进位时高字节会翻转，仅对该情形限次重读，不掩盖总线错误。
  for (attempt = 0U; attempt < EM7028_READ_RETRY_LIMIT; attempt++)
  {
    if ((bsp_soft_i2c_read_registers(bus, EM7028_I2C_ADDRESS,
                                     EM7028_HRS1_DATA_HIGH_REGISTER, &high_before, 1U) == 0U) ||
        (bsp_soft_i2c_read_registers(bus, EM7028_I2C_ADDRESS,
                                     EM7028_HRS1_DATA_LOW_REGISTER, &low, 1U) == 0U) ||
        (bsp_soft_i2c_read_registers(bus, EM7028_I2C_ADDRESS,
                                     EM7028_HRS1_DATA_HIGH_REGISTER, &high_after, 1U) == 0U))
    {
      return 0U;
    }
    if (high_before == high_after)
    {
      *raw = (uint16_t)(((uint16_t)high_before << 8) | low);
      return 1U;
    }
  }

  return 0U;
}
