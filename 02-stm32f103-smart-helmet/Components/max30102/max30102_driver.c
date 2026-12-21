#include "max30102_driver.h"

#define MAX30102_I2C_ADDR 0xAEU
#define MAX30102_INT_STATUS_1_REG 0x00U
#define MAX30102_INT_STATUS_2_REG 0x01U
#define MAX30102_INT_ENABLE_1_REG 0x02U
#define MAX30102_INT_ENABLE_2_REG 0x03U
#define MAX30102_FIFO_WR_PTR_REG 0x04U
#define MAX30102_OVF_COUNTER_REG 0x05U
#define MAX30102_FIFO_RD_PTR_REG 0x06U
#define MAX30102_FIFO_DATA_REG 0x07U
#define MAX30102_FIFO_CONFIG_REG 0x08U
#define MAX30102_MODE_CONFIG_REG 0x09U
#define MAX30102_SPO2_CONFIG_REG 0x0AU
#define MAX30102_LED1_PA_REG 0x0CU
#define MAX30102_LED2_PA_REG 0x0DU
#define MAX30102_MULTI_LED_CTRL1_REG 0x11U
#define MAX30102_PART_ID_REG 0xFFU

#define MAX30102_PART_ID 0x15U
#define MAX30102_I2C_TIMEOUT_MS 100U
#define MAX30102_RESET_TIMEOUT_MS 100U

#define MAX30102_MODE_RESET 0x40U
#define MAX30102_MODE_MULTI_LED 0x07U
#define MAX30102_FIFO_DEPTH 32U

static max30102_status_t max30102_convert_soft_i2c_status(soft_i2c_status_t status)
{
  if (status == SOFT_I2C_OK)
  {
    return MAX30102_STATUS_OK;
  }

  return MAX30102_STATUS_ERROR_I2C;
}

static max30102_status_t max30102_write_u8(soft_i2c_bus_t *bus, uint8_t reg, uint8_t value)
{
  return max30102_convert_soft_i2c_status(soft_i2c_write_reg(bus, MAX30102_I2C_ADDR, reg, value));
}

static max30102_status_t max30102_read_u8(soft_i2c_bus_t *bus, uint8_t reg, uint8_t *value)
{
  return max30102_convert_soft_i2c_status(soft_i2c_read_reg(bus, MAX30102_I2C_ADDR, reg, value));
}

static max30102_status_t max30102_wait_reset_done(soft_i2c_bus_t *bus)
{
  uint32_t start = HAL_GetTick();
  uint8_t mode = MAX30102_MODE_RESET;

  while ((mode & MAX30102_MODE_RESET) != 0U)
  {
    if (max30102_read_u8(bus, MAX30102_MODE_CONFIG_REG, &mode) != MAX30102_STATUS_OK)
    {
      return MAX30102_STATUS_ERROR_I2C;
    }

    if ((uint32_t)(HAL_GetTick() - start) > MAX30102_RESET_TIMEOUT_MS)
    {
      return MAX30102_STATUS_ERROR_TIMEOUT;
    }
  }

  return MAX30102_STATUS_OK;
}

max30102_status_t max30102_driver_clear_fifo(max30102_driver_t *driver)
{
  if ((driver == 0) || (driver->bus == 0))
  {
    return MAX30102_STATUS_ERROR_PARAM;
  }

  if (max30102_write_u8(driver->bus, MAX30102_FIFO_WR_PTR_REG, 0x00U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(driver->bus, MAX30102_OVF_COUNTER_REG, 0x00U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(driver->bus, MAX30102_FIFO_RD_PTR_REG, 0x00U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  return MAX30102_STATUS_OK;
}

max30102_status_t max30102_driver_init(max30102_driver_t *driver, soft_i2c_bus_t *bus)
{
  uint8_t part_id = 0U;
  uint8_t dummy = 0U;

  if ((driver == 0) || (bus == 0))
  {
    return MAX30102_STATUS_ERROR_PARAM;
  }

  driver->bus = bus;
  driver->initialized = 0U;

  if (max30102_read_u8(bus, MAX30102_PART_ID_REG, &part_id) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (part_id != MAX30102_PART_ID)
  {
    return MAX30102_STATUS_ERROR_ID;
  }

  if (max30102_write_u8(bus, MAX30102_MODE_CONFIG_REG, MAX30102_MODE_RESET) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_wait_reset_done(bus) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_TIMEOUT;
  }

  (void)max30102_read_u8(bus, MAX30102_INT_STATUS_1_REG, &dummy);
  (void)max30102_read_u8(bus, MAX30102_INT_STATUS_2_REG, &dummy);

  if (max30102_driver_clear_fifo(driver) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_INT_ENABLE_1_REG, 0x00U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_INT_ENABLE_2_REG, 0x00U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_FIFO_CONFIG_REG, 0x5FU) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_SPO2_CONFIG_REG, 0x27U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_LED1_PA_REG, 0x24U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_LED2_PA_REG, 0x24U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_MULTI_LED_CTRL1_REG, 0x21U) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_write_u8(bus, MAX30102_MODE_CONFIG_REG, MAX30102_MODE_MULTI_LED) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  driver->initialized = 1U;
  return MAX30102_STATUS_OK;
}

max30102_status_t max30102_driver_get_available(max30102_driver_t *driver, uint8_t *available)
{
  uint8_t write_ptr;
  uint8_t read_ptr;

  if ((driver == 0) || (available == 0) || (driver->bus == 0))
  {
    return MAX30102_STATUS_ERROR_PARAM;
  }

  if (driver->initialized == 0U)
  {
    return MAX30102_STATUS_ERROR_ID;
  }

  if (max30102_read_u8(driver->bus, MAX30102_FIFO_WR_PTR_REG, &write_ptr) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  if (max30102_read_u8(driver->bus, MAX30102_FIFO_RD_PTR_REG, &read_ptr) != MAX30102_STATUS_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  write_ptr &= 0x1FU;
  read_ptr &= 0x1FU;
  *available = (uint8_t)((write_ptr - read_ptr) & 0x1FU);

  if (*available > MAX30102_FIFO_DEPTH)
  {
    *available = MAX30102_FIFO_DEPTH;
  }

  return MAX30102_STATUS_OK;
}

max30102_status_t max30102_driver_read_sample(max30102_driver_t *driver, max30102_sample_t *sample)
{
  uint8_t data[6];

  if ((driver == 0) || (sample == 0) || (driver->bus == 0))
  {
    return MAX30102_STATUS_ERROR_PARAM;
  }

  if (driver->initialized == 0U)
  {
    return MAX30102_STATUS_ERROR_ID;
  }

  if (soft_i2c_read_multi(driver->bus, MAX30102_I2C_ADDR, MAX30102_FIFO_DATA_REG, data, 6U) != SOFT_I2C_OK)
  {
    return MAX30102_STATUS_ERROR_I2C;
  }

  sample->red = (((uint32_t)data[0] << 16) | ((uint32_t)data[1] << 8) | data[2]) & 0x03FFFFU;
  sample->ir = (((uint32_t)data[3] << 16) | ((uint32_t)data[4] << 8) | data[5]) & 0x03FFFFU;

  return MAX30102_STATUS_OK;
}
