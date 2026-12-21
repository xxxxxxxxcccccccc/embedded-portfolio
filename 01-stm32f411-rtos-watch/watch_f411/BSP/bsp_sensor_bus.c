/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_sensor_bus.h"
#include <stddef.h>

static bsp_soft_i2c_t s_sensor_bus = {GPIOB, GPIO_PIN_13, GPIO_PIN_14, 0U};

const bsp_soft_i2c_t *bsp_sensor_bus_init(void)
{
  GPIO_InitTypeDef pins = {0};

  __HAL_RCC_GPIOB_CLK_ENABLE();
  pins.Pin = s_sensor_bus.sda_pin | s_sensor_bus.scl_pin;
  pins.Mode = GPIO_MODE_OUTPUT_OD;
  pins.Pull = GPIO_PULLUP;
  pins.Speed = GPIO_SPEED_FREQ_LOW;
  // 配置为开漏输出前先释放两条线，避免初始化时拉低总线。
  HAL_GPIO_WritePin(s_sensor_bus.port, (uint16_t)pins.Pin, GPIO_PIN_SET);
  HAL_GPIO_Init(s_sensor_bus.port, &pins);

  if (bsp_soft_i2c_init(&s_sensor_bus) == 0U)
  {
    return NULL;
  }
  return &s_sensor_bus;
}
