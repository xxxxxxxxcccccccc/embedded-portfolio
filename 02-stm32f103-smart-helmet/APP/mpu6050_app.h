#ifndef __MPU6050_APP_H__
#define __MPU6050_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "mpu6050_driver.h"
#include <stdint.h>

typedef struct
{
  int16_t ax_mg;
  int16_t ay_mg;
  int16_t az_mg;
  int16_t gx_dps;
  int16_t gy_dps;
  int16_t gz_dps;
  int16_t angle_x_x10;
  int16_t angle_y_x10;
  int16_t angle_z_x10;
  int16_t temperature_x10;
  uint8_t fall_detected;
  mpu6050_status_t status;
  uint8_t valid;
  uint32_t last_update_ms;
} mpu6050_app_data_t;

void mpu6050_app_init(void);
void mpu6050_app_task(void);
uint8_t mpu6050_app_get_snapshot(mpu6050_app_data_t *out);
mpu6050_status_t mpu6050_app_get_status(void);

#ifdef __cplusplus
}
#endif

#endif
