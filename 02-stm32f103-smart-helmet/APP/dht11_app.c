#include "dht11_app.h"

#include "main.h"

#define DHT11_APP_POWER_ON_DELAY_MS 1000U

static dht11_app_data_t dht11_latest;

void dht11_app_init(void)
{
  dht11_latest.temperature_x10 = 0;
  dht11_latest.humidity_x10 = 0;
  dht11_latest.status = DHT11_STATUS_ERROR_TIMEOUT;
  dht11_latest.valid = 0U;
  dht11_latest.last_update_ms = 0U;

  dht11_driver_init_pin(DHT11_DATA_GPIO_Port, DHT11_DATA_Pin);
}

void dht11_app_task(void)
{
  dht11_data_t data;
  dht11_status_t status;

  if (HAL_GetTick() < DHT11_APP_POWER_ON_DELAY_MS)
  {
    return;
  }

  status = dht11_driver_read(DHT11_DATA_GPIO_Port, DHT11_DATA_Pin, &data);
  dht11_latest.status = status;

  if (status != DHT11_STATUS_OK)
  {
    return;
  }

  dht11_latest.temperature_x10 = data.temperature_x10;
  dht11_latest.humidity_x10 = data.humidity_x10;
  dht11_latest.valid = 1U;
  dht11_latest.last_update_ms = HAL_GetTick();
}

uint8_t dht11_app_get_snapshot(dht11_app_data_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = dht11_latest;
  return dht11_latest.valid;
}

dht11_status_t dht11_app_get_status(void)
{
  return dht11_latest.status;
}
