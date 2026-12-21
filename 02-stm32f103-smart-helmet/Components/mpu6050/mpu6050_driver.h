#ifndef __MPU6050_DRIVER_H__
#define __MPU6050_DRIVER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "i2c.h"
#include <stdint.h>

typedef enum
{
  MPU6050_STATUS_OK = 0,
  MPU6050_STATUS_ERROR_PARAM,
  MPU6050_STATUS_ERROR_I2C,
  MPU6050_STATUS_ERROR_ID
} mpu6050_status_t;

typedef struct
{
  double q_angle;
  double q_bias;
  double r_measure;
  double angle;
  double bias;
  double p[2][2];
} mpu6050_kalman_t;

typedef struct
{
  int16_t accel_x_raw;
  int16_t accel_y_raw;
  int16_t accel_z_raw;
  double ax_g;
  double ay_g;
  double az_g;

  int16_t gyro_x_raw;
  int16_t gyro_y_raw;
  int16_t gyro_z_raw;
  double gx_dps;
  double gy_dps;
  double gz_dps;

  float temperature_c;

  double angle_x;
  double angle_y;
  double angle_z;
} mpu6050_data_t;

typedef struct
{
  I2C_HandleTypeDef *i2c;
  uint16_t address;
  mpu6050_kalman_t kalman_x;
  mpu6050_kalman_t kalman_y;
  mpu6050_kalman_t kalman_z;
  uint32_t last_tick;
  double gyro_z_bias_dps;
  double yaw_angle;
  uint8_t initialized;
} mpu6050_driver_t;

mpu6050_status_t mpu6050_driver_init(mpu6050_driver_t *driver, I2C_HandleTypeDef *i2c);
mpu6050_status_t mpu6050_driver_read_all(mpu6050_driver_t *driver, mpu6050_data_t *data);

#ifdef __cplusplus
}
#endif

#endif
