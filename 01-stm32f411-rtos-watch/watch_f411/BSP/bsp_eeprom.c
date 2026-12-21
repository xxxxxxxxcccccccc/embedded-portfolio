/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_eeprom.h"
#include "bsp_soft_i2c.h"
#include <stddef.h>
#include <string.h>

#define EEPROM_ADDRESS 0x50U
#define EEPROM_WRITE_CYCLE_MS 3U

static bsp_soft_i2c_t s_bus = {GPIOA, GPIO_PIN_11, GPIO_PIN_12, 0U};

uint8_t bsp_eeprom_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  gpio.Pin = s_bus.sda_pin | s_bus.scl_pin;
  gpio.Mode = GPIO_MODE_OUTPUT_OD;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  // 先把输出锁存为高，切到开漏输出时直接释放总线。
  HAL_GPIO_WritePin(s_bus.port, (uint16_t)gpio.Pin, GPIO_PIN_SET);
  HAL_GPIO_Init(s_bus.port, &gpio);
  return bsp_soft_i2c_init(&s_bus) && bsp_soft_i2c_recover(&s_bus);
}

uint8_t bsp_eeprom_read_page(uint8_t address, uint8_t page[BSP_EEPROM_PAGE_SIZE])
{
  if ((address % BSP_EEPROM_PAGE_SIZE) != 0U)
  {
    return 0U;
  }
  return bsp_soft_i2c_read_registers(&s_bus, EEPROM_ADDRESS, address, page, BSP_EEPROM_PAGE_SIZE);
}

uint8_t bsp_eeprom_write_page(uint8_t address, const uint8_t page[BSP_EEPROM_PAGE_SIZE])
{
  uint8_t message[1U + BSP_EEPROM_PAGE_SIZE];
  uint8_t ok;

  if (((address % BSP_EEPROM_PAGE_SIZE) != 0U) || (page == NULL))
  {
    return 0U;
  }
  message[0] = address;
  memcpy(&message[1], page, BSP_EEPROM_PAGE_SIZE);
  ok = bsp_soft_i2c_write(&s_bus, EEPROM_ADDRESS, message, sizeof(message));
  // STOP 后 EEPROM 仍在写入，包括传输途中失败后产生的部分页写。
  HAL_Delay(EEPROM_WRITE_CYCLE_MS);
  return ok;
}
