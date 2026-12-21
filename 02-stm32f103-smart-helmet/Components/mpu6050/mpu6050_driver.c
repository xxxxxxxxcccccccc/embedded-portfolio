#include "mpu6050_driver.h"

#include <math.h>

#define MPU6050_ADDR_LOW 0xD0U
#define MPU6050_ADDR_HIGH 0xD2U
#define MPU6050_WHO_AM_I_REG 0x75U
#define MPU6050_PWR_MGMT_1_REG 0x6BU
#define MPU6050_SMPLRT_DIV_REG 0x19U
#define MPU6050_ACCEL_CONFIG_REG 0x1CU
#define MPU6050_GYRO_CONFIG_REG 0x1BU
#define MPU6050_ACCEL_XOUT_H_REG 0x3BU
#define MPU6050_WHO_AM_I_VALUE 0x68U
#define MPU6050_I2C_TIMEOUT_MS 100U
#define MPU6050_RAD_TO_DEG 57.295779513082320876798154814105
#define MPU6050_ACCEL_SCALE_2G 16384.0
#define MPU6050_ACCEL_Z_CORRECTOR 14418.0
#define MPU6050_GYRO_SCALE_250DPS 131.0
#define MPU6050_GYRO_Z_CALIBRATION_SAMPLES 120U
#define MPU6050_GYRO_Z_CALIBRATION_DELAY_MS 2U
#define MPU6050_GYRO_Z_DEADBAND_DPS 0.08
#define MPU6050_MAX_DT_SECONDS 0.1

static void mpu6050_kalman_init(mpu6050_kalman_t *kalman)
{
  kalman->q_angle = 0.001;
  kalman->q_bias = 0.003;
  kalman->r_measure = 0.03;
  kalman->angle = 0.0;
  kalman->bias = 0.0;
  kalman->p[0][0] = 0.0;
  kalman->p[0][1] = 0.0;
  kalman->p[1][0] = 0.0;
  kalman->p[1][1] = 0.0;
}

static double mpu6050_kalman_get_angle(mpu6050_kalman_t *kalman, double new_angle, double new_rate, double dt)
{
  double rate = new_rate - kalman->bias;
  double s;
  double k[2];
  double y;
  double p00_temp;
  double p01_temp;

  kalman->angle += dt * rate;

  kalman->p[0][0] += dt * ((dt * kalman->p[1][1]) - kalman->p[0][1] - kalman->p[1][0] + kalman->q_angle);
  kalman->p[0][1] -= dt * kalman->p[1][1];
  kalman->p[1][0] -= dt * kalman->p[1][1];
  kalman->p[1][1] += kalman->q_bias * dt;

  s = kalman->p[0][0] + kalman->r_measure;
  k[0] = kalman->p[0][0] / s;
  k[1] = kalman->p[1][0] / s;

  y = new_angle - kalman->angle;
  kalman->angle += k[0] * y;
  kalman->bias += k[1] * y;

  p00_temp = kalman->p[0][0];
  p01_temp = kalman->p[0][1];

  kalman->p[0][0] -= k[0] * p00_temp;
  kalman->p[0][1] -= k[0] * p01_temp;
  kalman->p[1][0] -= k[1] * p00_temp;
  kalman->p[1][1] -= k[1] * p01_temp;

  return kalman->angle;
}

static mpu6050_status_t mpu6050_write_u8(I2C_HandleTypeDef *i2c, uint16_t address, uint8_t reg, uint8_t value)
{
  if (HAL_I2C_Mem_Write(i2c, address, reg, I2C_MEMADD_SIZE_8BIT, &value, 1U, MPU6050_I2C_TIMEOUT_MS) != HAL_OK)
  {
    return MPU6050_STATUS_ERROR_I2C;
  }

  return MPU6050_STATUS_OK;
}

static mpu6050_status_t mpu6050_calibrate_gyro_z(mpu6050_driver_t *driver)
{
  uint8_t rec_data[14];
  int32_t raw_sum = 0;
  uint32_t index;

  for (index = 0U; index < MPU6050_GYRO_Z_CALIBRATION_SAMPLES; index++)
  {
    int16_t gyro_z_raw;

    if (HAL_I2C_Mem_Read(driver->i2c,
                         driver->address,
                         MPU6050_ACCEL_XOUT_H_REG,
                         I2C_MEMADD_SIZE_8BIT,
                         rec_data,
                         14U,
                         MPU6050_I2C_TIMEOUT_MS) != HAL_OK)
    {
      return MPU6050_STATUS_ERROR_I2C;
    }

    gyro_z_raw = (int16_t)((rec_data[12] << 8) | rec_data[13]);
    raw_sum += gyro_z_raw;
    HAL_Delay(MPU6050_GYRO_Z_CALIBRATION_DELAY_MS);
  }

  driver->gyro_z_bias_dps = ((double)raw_sum / (double)MPU6050_GYRO_Z_CALIBRATION_SAMPLES) / MPU6050_GYRO_SCALE_250DPS;
  return MPU6050_STATUS_OK;
}

mpu6050_status_t mpu6050_driver_init(mpu6050_driver_t *driver, I2C_HandleTypeDef *i2c)
{
  uint8_t check = 0U;
  mpu6050_status_t status;

  if ((driver == 0) || (i2c == 0))
  {
    return MPU6050_STATUS_ERROR_PARAM;
  }

  driver->i2c = i2c;
  driver->address = MPU6050_ADDR_LOW;
  driver->last_tick = HAL_GetTick();
  driver->gyro_z_bias_dps = 0.0;
  driver->yaw_angle = 0.0;
  driver->initialized = 0U;
  mpu6050_kalman_init(&driver->kalman_x);
  mpu6050_kalman_init(&driver->kalman_y);
  mpu6050_kalman_init(&driver->kalman_z);

  if (HAL_I2C_Mem_Read(i2c, MPU6050_ADDR_LOW, MPU6050_WHO_AM_I_REG, I2C_MEMADD_SIZE_8BIT, &check, 1U, MPU6050_I2C_TIMEOUT_MS) == HAL_OK)
  {
    driver->address = MPU6050_ADDR_LOW;
  }
  else if (HAL_I2C_Mem_Read(i2c, MPU6050_ADDR_HIGH, MPU6050_WHO_AM_I_REG, I2C_MEMADD_SIZE_8BIT, &check, 1U, MPU6050_I2C_TIMEOUT_MS) == HAL_OK)
  {
    driver->address = MPU6050_ADDR_HIGH;
  }
  else
  {
    return MPU6050_STATUS_ERROR_I2C;
  }

  if (check != MPU6050_WHO_AM_I_VALUE)
  {
    return MPU6050_STATUS_ERROR_ID;
  }

  if (mpu6050_write_u8(i2c, driver->address, MPU6050_PWR_MGMT_1_REG, 0x00U) != MPU6050_STATUS_OK)
  {
    return MPU6050_STATUS_ERROR_I2C;
  }

  if (mpu6050_write_u8(i2c, driver->address, MPU6050_SMPLRT_DIV_REG, 0x07U) != MPU6050_STATUS_OK)
  {
    return MPU6050_STATUS_ERROR_I2C;
  }

  if (mpu6050_write_u8(i2c, driver->address, MPU6050_ACCEL_CONFIG_REG, 0x00U) != MPU6050_STATUS_OK)
  {
    return MPU6050_STATUS_ERROR_I2C;
  }

  if (mpu6050_write_u8(i2c, driver->address, MPU6050_GYRO_CONFIG_REG, 0x00U) != MPU6050_STATUS_OK)
  {
    return MPU6050_STATUS_ERROR_I2C;
  }

  status = mpu6050_calibrate_gyro_z(driver);
  if (status != MPU6050_STATUS_OK)
  {
    return status;
  }

  driver->last_tick = HAL_GetTick();
  driver->initialized = 1U;
  return MPU6050_STATUS_OK;
}

mpu6050_status_t mpu6050_driver_read_all(mpu6050_driver_t *driver, mpu6050_data_t *data)
{
  uint8_t rec_data[14];
  int16_t temp_raw;
  uint32_t now;
  double dt;
  double roll;
  double roll_sqrt;
  double pitch;

  if ((driver == 0) || (data == 0) || (driver->i2c == 0))
  {
    return MPU6050_STATUS_ERROR_PARAM;
  }

  if (driver->initialized == 0U)
  {
    return MPU6050_STATUS_ERROR_ID;
  }

  if (HAL_I2C_Mem_Read(driver->i2c, driver->address, MPU6050_ACCEL_XOUT_H_REG, I2C_MEMADD_SIZE_8BIT, rec_data, 14U, MPU6050_I2C_TIMEOUT_MS) != HAL_OK)
  {
    return MPU6050_STATUS_ERROR_I2C;
  }

  data->accel_x_raw = (int16_t)((rec_data[0] << 8) | rec_data[1]);
  data->accel_y_raw = (int16_t)((rec_data[2] << 8) | rec_data[3]);
  data->accel_z_raw = (int16_t)((rec_data[4] << 8) | rec_data[5]);
  temp_raw = (int16_t)((rec_data[6] << 8) | rec_data[7]);
  data->gyro_x_raw = (int16_t)((rec_data[8] << 8) | rec_data[9]);
  data->gyro_y_raw = (int16_t)((rec_data[10] << 8) | rec_data[11]);
  data->gyro_z_raw = (int16_t)((rec_data[12] << 8) | rec_data[13]);

  data->ax_g = data->accel_x_raw / MPU6050_ACCEL_SCALE_2G;
  data->ay_g = data->accel_y_raw / MPU6050_ACCEL_SCALE_2G;
  data->az_g = data->accel_z_raw / MPU6050_ACCEL_Z_CORRECTOR;
  data->temperature_c = ((float)temp_raw / 340.0f) + 36.53f;
  data->gx_dps = data->gyro_x_raw / MPU6050_GYRO_SCALE_250DPS;
  data->gy_dps = data->gyro_y_raw / MPU6050_GYRO_SCALE_250DPS;
  data->gz_dps = (data->gyro_z_raw / MPU6050_GYRO_SCALE_250DPS) - driver->gyro_z_bias_dps;

  if ((data->gz_dps > -MPU6050_GYRO_Z_DEADBAND_DPS) && (data->gz_dps < MPU6050_GYRO_Z_DEADBAND_DPS))
  {
    data->gz_dps = 0.0;
  }

  now = HAL_GetTick();
  dt = (double)(now - driver->last_tick) / 1000.0;
  driver->last_tick = now;
  if (dt <= 0.0)
  {
    dt = 0.001;
  }
  else if (dt > MPU6050_MAX_DT_SECONDS)
  {
    dt = MPU6050_MAX_DT_SECONDS;
  }

  roll_sqrt = sqrt(((double)data->accel_x_raw * data->accel_x_raw) + ((double)data->accel_z_raw * data->accel_z_raw));
  if (roll_sqrt != 0.0)
  {
    roll = atan(data->accel_y_raw / roll_sqrt) * MPU6050_RAD_TO_DEG;
  }
  else
  {
    roll = 0.0;
  }

  pitch = atan2(-data->accel_x_raw, data->accel_z_raw) * MPU6050_RAD_TO_DEG;
  if (((pitch < -90.0) && (data->angle_y > 90.0)) || ((pitch > 90.0) && (data->angle_y < -90.0)))
  {
    driver->kalman_y.angle = pitch;
    data->angle_y = pitch;
  }
  else
  {
    data->angle_y = mpu6050_kalman_get_angle(&driver->kalman_y, pitch, data->gy_dps, dt);
  }

  if (fabs(data->angle_y) > 90.0)
  {
    data->gx_dps = -data->gx_dps;
  }

  data->angle_x = mpu6050_kalman_get_angle(&driver->kalman_x, roll, data->gx_dps, dt);
  driver->yaw_angle += data->gz_dps * dt;
  data->angle_z = driver->yaw_angle;

  return MPU6050_STATUS_OK;
}
