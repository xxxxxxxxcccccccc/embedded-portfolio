/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_soft_i2c.h"
#include <stddef.h>

#define I2C_PHASE_US 5U
#define I2C_SCL_TIMEOUT_US 500U

static void delay_us(const bsp_soft_i2c_t *bus, uint32_t us)
{
  uint32_t start = DWT->CYCCNT;
  while ((uint32_t)(DWT->CYCCNT - start) < us * bus->ticks_per_us)
  {
    __NOP();
  }
}

static void set_sda(const bsp_soft_i2c_t *bus, GPIO_PinState state)
{
  HAL_GPIO_WritePin(bus->port, bus->sda_pin, state);
}

static void scl_low(const bsp_soft_i2c_t *bus)
{
  HAL_GPIO_WritePin(bus->port, bus->scl_pin, GPIO_PIN_RESET);
  delay_us(bus, I2C_PHASE_US);
}

static uint8_t scl_high(const bsp_soft_i2c_t *bus)
{
  uint32_t start = DWT->CYCCNT;

  // 开漏写高只释放引脚，等待实际高电平以支持时钟拉伸。
  HAL_GPIO_WritePin(bus->port, bus->scl_pin, GPIO_PIN_SET);
  while (HAL_GPIO_ReadPin(bus->port, bus->scl_pin) == GPIO_PIN_RESET)
  {
    if ((uint32_t)(DWT->CYCCNT - start) >= I2C_SCL_TIMEOUT_US * bus->ticks_per_us)
    {
      // 任务被高优先级抢占越过超时窗口时，退前复核引脚电平，避免假超时。
      if (HAL_GPIO_ReadPin(bus->port, bus->scl_pin) != GPIO_PIN_RESET)
      {
        break;
      }
      return 0U;
    }
  }
  delay_us(bus, I2C_PHASE_US);
  return 1U;
}

static uint8_t start_condition(const bsp_soft_i2c_t *bus)
{
  set_sda(bus, GPIO_PIN_SET);
  delay_us(bus, I2C_PHASE_US);
  if ((scl_high(bus) == 0U) || (HAL_GPIO_ReadPin(bus->port, bus->sda_pin) == GPIO_PIN_RESET))
  {
    return 0U;
  }
  set_sda(bus, GPIO_PIN_RESET);
  delay_us(bus, I2C_PHASE_US);
  scl_low(bus);
  return 1U;
}

static uint8_t stop_condition(const bsp_soft_i2c_t *bus)
{
  uint8_t clock_released;

  scl_low(bus);
  set_sda(bus, GPIO_PIN_RESET);
  delay_us(bus, I2C_PHASE_US);
  clock_released = scl_high(bus);
  set_sda(bus, GPIO_PIN_SET);
  delay_us(bus, I2C_PHASE_US);
  return (clock_released != 0U) &&
         (HAL_GPIO_ReadPin(bus->port, bus->sda_pin) == GPIO_PIN_SET);
}

static uint8_t write_byte(const bsp_soft_i2c_t *bus, uint8_t value)
{
  uint8_t bit;
  uint8_t ack;

  for (bit = 0U; bit < 8U; bit++)
  {
    set_sda(bus, (value & 0x80U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    delay_us(bus, I2C_PHASE_US);
    if (scl_high(bus) == 0U)
    {
      return 0U;
    }
    scl_low(bus);
    value <<= 1;
  }
  // 设备在第九拍把 SDA 拉低表示应答。
  set_sda(bus, GPIO_PIN_SET);
  delay_us(bus, I2C_PHASE_US);
  if (scl_high(bus) == 0U)
  {
    return 0U;
  }
  ack = (HAL_GPIO_ReadPin(bus->port, bus->sda_pin) == GPIO_PIN_RESET);
  scl_low(bus);
  return ack;
}

static uint8_t read_byte(const bsp_soft_i2c_t *bus, uint8_t *value, uint8_t last)
{
  uint8_t bit;
  uint8_t result = 0U;

  set_sda(bus, GPIO_PIN_SET);
  for (bit = 0U; bit < 8U; bit++)
  {
    if (scl_high(bus) == 0U)
    {
      return 0U;
    }
    result = (uint8_t)((result << 1) |
                       (HAL_GPIO_ReadPin(bus->port, bus->sda_pin) == GPIO_PIN_SET));
    scl_low(bus);
  }
  // 最后一字节用 NACK 结束读取，其它字节用 ACK 请求后续数据。
  set_sda(bus, last ? GPIO_PIN_SET : GPIO_PIN_RESET);
  delay_us(bus, I2C_PHASE_US);
  if (scl_high(bus) == 0U)
  {
    return 0U;
  }
  scl_low(bus);
  set_sda(bus, GPIO_PIN_SET);
  *value = result;
  return 1U;
}

uint8_t bsp_soft_i2c_init(bsp_soft_i2c_t *bus)
{
  uint32_t before;

  bus->ticks_per_us = HAL_RCC_GetHCLKFreq() / 1000000U;
  // 两条软件 I²C 共用 DWT 时基，启用时不重置计数器。
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  before = DWT->CYCCNT;
  __NOP();
  __NOP();
  __NOP();
  __NOP();
  if ((bus->ticks_per_us == 0U) || (DWT->CYCCNT == before))
  {
    bus->ticks_per_us = 0U;
    return 0U;
  }
  return 1U;
}

uint8_t bsp_soft_i2c_recover(const bsp_soft_i2c_t *bus)
{
  uint8_t pulse;

  if ((bus == NULL) || (bus->ticks_per_us == 0U))
  {
    return 0U;
  }

  set_sda(bus, GPIO_PIN_SET);
  if (scl_high(bus) == 0U)
  {
    return 0U;
  }
  if (HAL_GPIO_ReadPin(bus->port, bus->sda_pin) == GPIO_PIN_SET)
  {
    return 1U;
  }

  for (pulse = 0U; pulse < 9U; pulse++)
  {
    scl_low(bus);
    if (scl_high(bus) == 0U)
    {
      return 0U;
    }
    if (HAL_GPIO_ReadPin(bus->port, bus->sda_pin) == GPIO_PIN_SET)
    {
      return stop_condition(bus);
    }
  }
  return 0U;
}

static uint8_t transfer_args_valid(const bsp_soft_i2c_t *bus, uint8_t address,
                                   const uint8_t *bytes, uint8_t length)
{
  return (bus != NULL) && (bus->ticks_per_us != 0U) &&
         (address <= 0x7FU) && (bytes != NULL) && (length != 0U);
}

static uint8_t finish_read(const bsp_soft_i2c_t *bus, uint8_t ok, uint8_t *bytes, uint8_t length)
{
  uint8_t i;

  for (i = 0U; (i < length) && (ok != 0U); i++)
  {
    ok = read_byte(bus, &bytes[i], i == length - 1U);
  }
  // 即使地址或任一字节传输失败，也要尝试释放总线。
  return stop_condition(bus) && ok;
}

uint8_t bsp_soft_i2c_read(const bsp_soft_i2c_t *bus, uint8_t address,
                          uint8_t *bytes, uint8_t length)
{
  uint8_t ok;

  if (transfer_args_valid(bus, address, bytes, length) == 0U)
  {
    return 0U;
  }

  ok = start_condition(bus) && write_byte(bus, (uint8_t)((address << 1) | 1U));
  return finish_read(bus, ok, bytes, length);
}

uint8_t bsp_soft_i2c_write(const bsp_soft_i2c_t *bus, uint8_t address,
                           const uint8_t *bytes, uint8_t length)
{
  uint8_t i;
  uint8_t ok;

  if (transfer_args_valid(bus, address, bytes, length) == 0U)
  {
    return 0U;
  }

  ok = start_condition(bus) && write_byte(bus, (uint8_t)(address << 1));
  for (i = 0U; (i < length) && (ok != 0U); i++)
  {
    ok = write_byte(bus, bytes[i]);
  }
  return stop_condition(bus) && ok;
}

uint8_t bsp_soft_i2c_read_registers(const bsp_soft_i2c_t *bus, uint8_t address,
                                   uint8_t reg, uint8_t *bytes, uint8_t length)
{
  uint8_t ok;

  if (transfer_args_valid(bus, address, bytes, length) == 0U)
  {
    return 0U;
  }

  ok = start_condition(bus) &&
       write_byte(bus, (uint8_t)(address << 1)) &&
       write_byte(bus, reg) &&
       start_condition(bus) &&
       write_byte(bus, (uint8_t)((address << 1) | 1U));
  return finish_read(bus, ok, bytes, length);
}

uint8_t bsp_soft_i2c_write_register(const bsp_soft_i2c_t *bus, uint8_t address,
                                   uint8_t reg, uint8_t value)
{
  const uint8_t bytes[] = {reg, value};

  return bsp_soft_i2c_write(bus, address, bytes, sizeof(bytes));
}
