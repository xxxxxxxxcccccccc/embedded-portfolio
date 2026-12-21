#include "soft_i2c.h"

static void soft_i2c_delay_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= 1U;
}

static void soft_i2c_delay_us(uint32_t us)
{
  uint32_t start = DWT->CYCCNT;
  uint32_t ticks_per_us = SystemCoreClock / 1000000U;
  uint32_t wait_ticks = us * ticks_per_us;

  while ((uint32_t)(DWT->CYCCNT - start) < wait_ticks)
  {
  }
}

static void soft_i2c_pin_high(GPIO_TypeDef *port, uint16_t pin)
{
  HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
}

static void soft_i2c_pin_low(GPIO_TypeDef *port, uint16_t pin)
{
  HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
}

static GPIO_PinState soft_i2c_read_sda(soft_i2c_bus_t *bus)
{
  return HAL_GPIO_ReadPin(bus->sda_port, bus->sda_pin);
}

static void soft_i2c_delay_bus(soft_i2c_bus_t *bus)
{
  soft_i2c_delay_us(bus->delay_us);
}

static void soft_i2c_start(soft_i2c_bus_t *bus)
{
  soft_i2c_pin_high(bus->sda_port, bus->sda_pin);
  soft_i2c_pin_high(bus->scl_port, bus->scl_pin);
  soft_i2c_delay_bus(bus);
  soft_i2c_pin_low(bus->sda_port, bus->sda_pin);
  soft_i2c_delay_bus(bus);
  soft_i2c_pin_low(bus->scl_port, bus->scl_pin);
  soft_i2c_delay_bus(bus);
}

static void soft_i2c_stop(soft_i2c_bus_t *bus)
{
  soft_i2c_pin_low(bus->sda_port, bus->sda_pin);
  soft_i2c_delay_bus(bus);
  soft_i2c_pin_high(bus->scl_port, bus->scl_pin);
  soft_i2c_delay_bus(bus);
  soft_i2c_pin_high(bus->sda_port, bus->sda_pin);
  soft_i2c_delay_bus(bus);
}

static soft_i2c_status_t soft_i2c_write_byte(soft_i2c_bus_t *bus, uint8_t byte)
{
  uint8_t mask;
  GPIO_PinState ack;

  for (mask = 0x80U; mask != 0U; mask >>= 1U)
  {
    if ((byte & mask) != 0U)
    {
      soft_i2c_pin_high(bus->sda_port, bus->sda_pin);
    }
    else
    {
      soft_i2c_pin_low(bus->sda_port, bus->sda_pin);
    }

    soft_i2c_delay_bus(bus);
    soft_i2c_pin_high(bus->scl_port, bus->scl_pin);
    soft_i2c_delay_bus(bus);
    soft_i2c_pin_low(bus->scl_port, bus->scl_pin);
    soft_i2c_delay_bus(bus);
  }

  soft_i2c_pin_high(bus->sda_port, bus->sda_pin);
  soft_i2c_delay_bus(bus);
  soft_i2c_pin_high(bus->scl_port, bus->scl_pin);
  soft_i2c_delay_bus(bus);
  ack = soft_i2c_read_sda(bus);
  soft_i2c_pin_low(bus->scl_port, bus->scl_pin);
  soft_i2c_delay_bus(bus);

  return (ack == GPIO_PIN_RESET) ? SOFT_I2C_OK : SOFT_I2C_ERROR_ACK;
}

static uint8_t soft_i2c_read_byte(soft_i2c_bus_t *bus, uint8_t ack)
{
  uint8_t index;
  uint8_t byte = 0U;

  soft_i2c_pin_high(bus->sda_port, bus->sda_pin);

  for (index = 0U; index < 8U; index++)
  {
    byte <<= 1U;
    soft_i2c_pin_high(bus->scl_port, bus->scl_pin);
    soft_i2c_delay_bus(bus);
    if (soft_i2c_read_sda(bus) == GPIO_PIN_SET)
    {
      byte |= 1U;
    }
    soft_i2c_pin_low(bus->scl_port, bus->scl_pin);
    soft_i2c_delay_bus(bus);
  }

  if (ack != 0U)
  {
    soft_i2c_pin_low(bus->sda_port, bus->sda_pin);
  }
  else
  {
    soft_i2c_pin_high(bus->sda_port, bus->sda_pin);
  }

  soft_i2c_delay_bus(bus);
  soft_i2c_pin_high(bus->scl_port, bus->scl_pin);
  soft_i2c_delay_bus(bus);
  soft_i2c_pin_low(bus->scl_port, bus->scl_pin);
  soft_i2c_pin_high(bus->sda_port, bus->sda_pin);
  soft_i2c_delay_bus(bus);

  return byte;
}

void soft_i2c_init(soft_i2c_bus_t *bus,
                   GPIO_TypeDef *scl_port,
                   uint16_t scl_pin,
                   GPIO_TypeDef *sda_port,
                   uint16_t sda_pin,
                   uint32_t delay_us)
{
  GPIO_InitTypeDef gpio = {0};

  if (bus == 0)
  {
    return;
  }

  soft_i2c_delay_init();

  bus->scl_port = scl_port;
  bus->scl_pin = scl_pin;
  bus->sda_port = sda_port;
  bus->sda_pin = sda_pin;
  bus->delay_us = delay_us;

  __HAL_RCC_GPIOB_CLK_ENABLE();

  gpio.Pin = scl_pin;
  gpio.Mode = GPIO_MODE_OUTPUT_OD;
  gpio.Pull = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(scl_port, &gpio);

  gpio.Pin = sda_pin;
  HAL_GPIO_Init(sda_port, &gpio);

  soft_i2c_pin_high(bus->scl_port, bus->scl_pin);
  soft_i2c_pin_high(bus->sda_port, bus->sda_pin);
}

soft_i2c_status_t soft_i2c_write_reg(soft_i2c_bus_t *bus, uint8_t dev_addr, uint8_t reg, uint8_t value)
{
  if (bus == 0)
  {
    return SOFT_I2C_ERROR_PARAM;
  }

  soft_i2c_start(bus);
  if (soft_i2c_write_byte(bus, dev_addr & 0xFEU) != SOFT_I2C_OK)
  {
    soft_i2c_stop(bus);
    return SOFT_I2C_ERROR_ACK;
  }
  if (soft_i2c_write_byte(bus, reg) != SOFT_I2C_OK)
  {
    soft_i2c_stop(bus);
    return SOFT_I2C_ERROR_ACK;
  }
  if (soft_i2c_write_byte(bus, value) != SOFT_I2C_OK)
  {
    soft_i2c_stop(bus);
    return SOFT_I2C_ERROR_ACK;
  }
  soft_i2c_stop(bus);

  return SOFT_I2C_OK;
}

soft_i2c_status_t soft_i2c_read_reg(soft_i2c_bus_t *bus, uint8_t dev_addr, uint8_t reg, uint8_t *value)
{
  return soft_i2c_read_multi(bus, dev_addr, reg, value, 1U);
}

soft_i2c_status_t soft_i2c_read_multi(soft_i2c_bus_t *bus, uint8_t dev_addr, uint8_t reg, uint8_t *data, uint16_t len)
{
  uint16_t index;

  if ((bus == 0) || (data == 0) || (len == 0U))
  {
    return SOFT_I2C_ERROR_PARAM;
  }

  soft_i2c_start(bus);
  if (soft_i2c_write_byte(bus, dev_addr & 0xFEU) != SOFT_I2C_OK)
  {
    soft_i2c_stop(bus);
    return SOFT_I2C_ERROR_ACK;
  }
  if (soft_i2c_write_byte(bus, reg) != SOFT_I2C_OK)
  {
    soft_i2c_stop(bus);
    return SOFT_I2C_ERROR_ACK;
  }

  soft_i2c_start(bus);
  if (soft_i2c_write_byte(bus, dev_addr | 0x01U) != SOFT_I2C_OK)
  {
    soft_i2c_stop(bus);
    return SOFT_I2C_ERROR_ACK;
  }

  for (index = 0U; index < len; index++)
  {
    data[index] = soft_i2c_read_byte(bus, (index + 1U) < len);
  }

  soft_i2c_stop(bus);
  return SOFT_I2C_OK;
}
