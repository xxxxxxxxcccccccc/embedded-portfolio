#include "mpu6050_app.h"

#include "helmet_alarm_config.h"
#include "i2c.h"

static mpu6050_driver_t mpu6050_driver;
static mpu6050_data_t mpu6050_data;
static mpu6050_app_data_t mpu6050_latest;
static uint32_t mpu6050_last_init_try_ms;

#define MPU6050_APP_RETRY_INTERVAL_MS 1000U

static int16_t mpu6050_double_to_i16(double value)
{
  if (value > 32767.0)
  {
    return 32767;
  }

  if (value < -32768.0)
  {
    return -32768;
  }

  return (int16_t)value;
}

static uint8_t mpu6050_abs_i16_over(int16_t value, int16_t threshold)
{
  int32_t magnitude = value;

  if (magnitude < 0)
  {
    magnitude = 0 - magnitude;
  }

  return (magnitude >= threshold) ? 1U : 0U;
}

static uint8_t mpu6050_app_check_fall(const mpu6050_app_data_t *data)
{
  if ((data == 0) || (data->valid == 0U))
  {
    return 0U;
  }

  if ((mpu6050_abs_i16_over(data->angle_x_x10, HELMET_ALARM_FALL_ANGLE_X10) != 0U) ||
      (mpu6050_abs_i16_over(data->angle_y_x10, HELMET_ALARM_FALL_ANGLE_X10) != 0U))
  {
    return 1U;
  }

  if ((mpu6050_abs_i16_over(data->ax_mg, HELMET_ALARM_FALL_ACCEL_MG) != 0U) ||
      (mpu6050_abs_i16_over(data->ay_mg, HELMET_ALARM_FALL_ACCEL_MG) != 0U) ||
      (mpu6050_abs_i16_over(data->az_mg, HELMET_ALARM_FALL_ACCEL_MG) != 0U))
  {
    return 1U;
  }

  return 0U;
}

void mpu6050_app_init(void)
{
  mpu6050_latest.ax_mg = 0;
  mpu6050_latest.ay_mg = 0;
  mpu6050_latest.az_mg = 0;
  mpu6050_latest.gx_dps = 0;
  mpu6050_latest.gy_dps = 0;
  mpu6050_latest.gz_dps = 0;
  mpu6050_latest.angle_x_x10 = 0;
  mpu6050_latest.angle_y_x10 = 0;
  mpu6050_latest.angle_z_x10 = 0;
  mpu6050_latest.temperature_x10 = 0;
  mpu6050_latest.fall_detected = 0U;
  mpu6050_last_init_try_ms = HAL_GetTick();
  mpu6050_latest.status = mpu6050_driver_init(&mpu6050_driver, &hi2c1);
  mpu6050_latest.valid = 0U;
  mpu6050_latest.last_update_ms = 0U;
}

void mpu6050_app_task(void)
{
  mpu6050_status_t status;

  if (mpu6050_latest.status != MPU6050_STATUS_OK)
  {
    uint32_t now = HAL_GetTick();

    if ((uint32_t)(now - mpu6050_last_init_try_ms) < MPU6050_APP_RETRY_INTERVAL_MS)
    {
      return;
    }

    mpu6050_last_init_try_ms = now;
    mpu6050_latest.status = mpu6050_driver_init(&mpu6050_driver, &hi2c1);
    return;
  }

  status = mpu6050_driver_read_all(&mpu6050_driver, &mpu6050_data);
  mpu6050_latest.status = status;
  if (status != MPU6050_STATUS_OK)
  {
    mpu6050_latest.valid = 0U;
    mpu6050_latest.fall_detected = 0U;
    return;
  }

  mpu6050_latest.ax_mg = mpu6050_double_to_i16(mpu6050_data.ax_g * 1000.0);
  mpu6050_latest.ay_mg = mpu6050_double_to_i16(mpu6050_data.ay_g * 1000.0);
  mpu6050_latest.az_mg = mpu6050_double_to_i16(mpu6050_data.az_g * 1000.0);
  mpu6050_latest.gx_dps = mpu6050_double_to_i16(mpu6050_data.gx_dps);
  mpu6050_latest.gy_dps = mpu6050_double_to_i16(mpu6050_data.gy_dps);
  mpu6050_latest.gz_dps = mpu6050_double_to_i16(mpu6050_data.gz_dps);
  mpu6050_latest.angle_x_x10 = mpu6050_double_to_i16(mpu6050_data.angle_x * 10.0);
  mpu6050_latest.angle_y_x10 = mpu6050_double_to_i16(mpu6050_data.angle_y * 10.0);
  mpu6050_latest.angle_z_x10 = mpu6050_double_to_i16(mpu6050_data.angle_z * 10.0);
  mpu6050_latest.temperature_x10 = mpu6050_double_to_i16((double)mpu6050_data.temperature_c * 10.0);
  mpu6050_latest.valid = 1U;
  mpu6050_latest.fall_detected = mpu6050_app_check_fall(&mpu6050_latest);
  mpu6050_latest.last_update_ms = HAL_GetTick();
}

uint8_t mpu6050_app_get_snapshot(mpu6050_app_data_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = mpu6050_latest;
  return mpu6050_latest.valid;
}

mpu6050_status_t mpu6050_app_get_status(void)
{
  return mpu6050_latest.status;
}
