#ifndef MPU6050_APP_H
#define MPU6050_APP_H

#include <stdint.h>

void Mpu6050_App_Init(void);
void Mpu6050_App_Task(void);
uint8_t Mpu6050_App_IsReady(void);
int32_t Mpu6050_App_GetYAngleCenti(void);
int32_t Mpu6050_App_GetZAngleCenti(void);
int32_t Mpu6050_App_GetYGyroCentiPerSecond(void);
int32_t Mpu6050_App_GetZGyroCentiPerSecond(void);

#endif

