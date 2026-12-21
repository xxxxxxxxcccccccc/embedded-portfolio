#include "dht11_driver.h"

#define DHT11_START_LOW_MS 20U
#define DHT11_START_RELEASE_US 30U
#define DHT11_TIMEOUT_US 120U
#define DHT11_BIT_ONE_THRESHOLD_US 40U

static void dht11_delay_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0U;
  DWT->CTRL |= 1U;
}

static void dht11_delay_us(uint32_t us)
{
  uint32_t start = DWT->CYCCNT;
  uint32_t ticks_per_us = SystemCoreClock / 1000000U;
  uint32_t wait_ticks = us * ticks_per_us;

  while ((uint32_t)(DWT->CYCCNT - start) < wait_ticks)
  {
  }
}

static uint32_t dht11_elapsed_us(uint32_t start_tick)
{
  uint32_t ticks_per_us = SystemCoreClock / 1000000U;

  if (ticks_per_us == 0U)
  {
    return 0U;
  }

  return (uint32_t)(DWT->CYCCNT - start_tick) / ticks_per_us;
}

static void dht11_set_output(GPIO_TypeDef *port, uint16_t pin)
{
  GPIO_InitTypeDef gpio = {0};

  gpio.Pin = pin;
  gpio.Mode = GPIO_MODE_OUTPUT_OD;
  gpio.Pull = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(port, &gpio);
}

static void dht11_set_input(GPIO_TypeDef *port, uint16_t pin)
{
  GPIO_InitTypeDef gpio = {0};

  gpio.Pin = pin;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(port, &gpio);
}

static uint8_t dht11_wait_level(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState level, uint32_t timeout_us)
{
  uint32_t start = DWT->CYCCNT;
  uint32_t ticks_per_us = SystemCoreClock / 1000000U;
  uint32_t timeout_ticks = timeout_us * ticks_per_us;

  if (timeout_ticks == 0U)
  {
    timeout_ticks = 1U;
  }

  while (HAL_GPIO_ReadPin(port, pin) != level)
  {
    if ((uint32_t)(DWT->CYCCNT - start) > timeout_ticks)
    {
      return 0U;
    }
  }

  return 1U;
}

void dht11_driver_init_pin(GPIO_TypeDef *port, uint16_t pin)
{
  if (port == 0)
  {
    return;
  }

  dht11_delay_init();
  dht11_set_output(port, pin);
  HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
}

dht11_status_t dht11_driver_read(GPIO_TypeDef *port, uint16_t pin, dht11_data_t *data)
{
  uint8_t bytes[5] = {0};
  uint8_t bit_index;
  uint8_t byte_index;
  uint8_t checksum;

  if ((port == 0) || (data == 0))
  {
    return DHT11_STATUS_ERROR_PARAM;
  }

  dht11_delay_init();

  dht11_set_output(port, pin);
  HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
  HAL_Delay(DHT11_START_LOW_MS);
  HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
  dht11_delay_us(DHT11_START_RELEASE_US);
  dht11_set_input(port, pin);

  if (dht11_wait_level(port, pin, GPIO_PIN_RESET, DHT11_TIMEOUT_US) == 0U)
  {
    dht11_set_output(port, pin);
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
    return DHT11_STATUS_ERROR_TIMEOUT;
  }

  if (dht11_wait_level(port, pin, GPIO_PIN_SET, DHT11_TIMEOUT_US) == 0U)
  {
    dht11_set_output(port, pin);
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
    return DHT11_STATUS_ERROR_TIMEOUT;
  }

  if (dht11_wait_level(port, pin, GPIO_PIN_RESET, DHT11_TIMEOUT_US) == 0U)
  {
    dht11_set_output(port, pin);
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
    return DHT11_STATUS_ERROR_TIMEOUT;
  }

  for (bit_index = 0U; bit_index < 40U; bit_index++)
  {
    uint32_t high_start;
    uint32_t high_us;

    if (dht11_wait_level(port, pin, GPIO_PIN_SET, DHT11_TIMEOUT_US) == 0U)
    {
      dht11_set_output(port, pin);
      HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
      return DHT11_STATUS_ERROR_TIMEOUT;
    }

    high_start = DWT->CYCCNT;

    if (dht11_wait_level(port, pin, GPIO_PIN_RESET, DHT11_TIMEOUT_US) == 0U)
    {
      dht11_set_output(port, pin);
      HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
      return DHT11_STATUS_ERROR_TIMEOUT;
    }

    high_us = dht11_elapsed_us(high_start);
    byte_index = bit_index / 8U;
    bytes[byte_index] <<= 1U;

    if (high_us > DHT11_BIT_ONE_THRESHOLD_US)
    {
      bytes[byte_index] |= 1U;
    }
  }

  dht11_set_output(port, pin);
  HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);

  checksum = (uint8_t)(bytes[0] + bytes[1] + bytes[2] + bytes[3]);
  if (checksum != bytes[4])
  {
    return DHT11_STATUS_ERROR_CHECKSUM;
  }

  data->humidity_int = bytes[0];
  data->humidity_dec = bytes[1];
  data->temperature_int = bytes[2];
  data->temperature_dec = bytes[3];
  data->humidity_x10 = (int16_t)((bytes[0] * 10) + bytes[1]);
  data->temperature_x10 = (int16_t)((bytes[2] * 10) + bytes[3]);

  return DHT11_STATUS_OK;
}
