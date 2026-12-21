#include "mpu6050_driver.h"

#include <math.h>
#include <stddef.h>

#include "i2c_driver.h"

#define MPU6050_ADDR 0x68U
#define MPU6050_WHO_AM_I_REG 0x75U
#define MPU6050_PWR_MGMT_1_REG 0x6BU
#define MPU6050_SMPLRT_DIV_REG 0x19U
#define MPU6050_ACCEL_CONFIG_REG 0x1CU
#define MPU6050_ACCEL_XOUT_H_REG 0x3BU
#define MPU6050_GYRO_CONFIG_REG 0x1BU

#define MPU6050_WHO_AM_I_VALUE 0x68U
#define MPU6050_RAD_TO_DEG 57.295779513082320876798154814105
#define MPU6050_ACCEL_Z_CORRECTOR 14418.0
#define MPU6050_DEFAULT_DT 0.01

typedef struct
{
    double Q_angle;
    double Q_bias;
    double R_measure;
    double angle;
    double bias;
    double P[2][2];
} Mpu6050_Kalman_t;

static Mpu6050_Kalman_t kalman_x = {0.001, 0.003, 0.03, 0.0, 0.0, {{0.0, 0.0}, {0.0, 0.0}}};
static Mpu6050_Kalman_t kalman_y = {0.001, 0.003, 0.03, 0.0, 0.0, {{0.0, 0.0}, {0.0, 0.0}}};
static uint32_t last_update_ms;
static double yaw_angle;

static double Mpu6050_KalmanGetAngle(Mpu6050_Kalman_t *kalman, double new_angle, double new_rate, double dt)
{
    double rate = new_rate - kalman->bias;
    double s;
    double k[2];
    double gap;
    double p00_temp;
    double p01_temp;

    kalman->angle += dt * rate;
    kalman->P[0][0] += dt * (dt * kalman->P[1][1] - kalman->P[0][1] - kalman->P[1][0] + kalman->Q_angle);
    kalman->P[0][1] -= dt * kalman->P[1][1];
    kalman->P[1][0] -= dt * kalman->P[1][1];
    kalman->P[1][1] += kalman->Q_bias * dt;

    s = kalman->P[0][0] + kalman->R_measure;
    k[0] = kalman->P[0][0] / s;
    k[1] = kalman->P[1][0] / s;

    gap = new_angle - kalman->angle;
    kalman->angle += k[0] * gap;
    kalman->bias += k[1] * gap;

    p00_temp = kalman->P[0][0];
    p01_temp = kalman->P[0][1];
    kalman->P[0][0] -= k[0] * p00_temp;
    kalman->P[0][1] -= k[0] * p01_temp;
    kalman->P[1][0] -= k[1] * p00_temp;
    kalman->P[1][1] -= k[1] * p01_temp;

    return kalman->angle;
}

static uint8_t Mpu6050_WriteByte(uint8_t reg_addr, uint8_t value)
{
    return I2c_Driver_WriteReg(MPU6050_ADDR, reg_addr, &value, 1U);
}

uint8_t Mpu6050_Driver_Init(uint32_t now_ms)
{
    uint8_t check = 0U;

    I2c_Driver_Init();

    if(I2c_Driver_ReadReg(MPU6050_ADDR, MPU6050_WHO_AM_I_REG, &check, 1U) != 0U)
    {
        return 1U;
    }

    if(check != MPU6050_WHO_AM_I_VALUE)
    {
        return 1U;
    }

    if(Mpu6050_WriteByte(MPU6050_PWR_MGMT_1_REG, 0x00U) != 0U)
    {
        return 1U;
    }
    if(Mpu6050_WriteByte(MPU6050_SMPLRT_DIV_REG, 0x07U) != 0U)
    {
        return 1U;
    }
    if(Mpu6050_WriteByte(MPU6050_ACCEL_CONFIG_REG, 0x00U) != 0U)
    {
        return 1U;
    }
    if(Mpu6050_WriteByte(MPU6050_GYRO_CONFIG_REG, 0x00U) != 0U)
    {
        return 1U;
    }

    kalman_x.angle = 0.0;
    kalman_y.angle = 0.0;
    yaw_angle = 0.0;
    last_update_ms = now_ms;
    return 0U;
}

uint8_t Mpu6050_Driver_ReadAll(Mpu6050_Data_t *data, uint32_t now_ms)
{
    uint8_t rx_data[14];
    int16_t temp;
    double dt;
    double roll;
    double roll_sqrt;
    double pitch;

    if(data == NULL)
    {
        return 1U;
    }

    if(I2c_Driver_ReadReg(MPU6050_ADDR, MPU6050_ACCEL_XOUT_H_REG, rx_data, sizeof(rx_data)) != 0U)
    {
        return 1U;
    }

    data->Accel_X_RAW = (int16_t)((rx_data[0] << 8) | rx_data[1]);
    data->Accel_Y_RAW = (int16_t)((rx_data[2] << 8) | rx_data[3]);
    data->Accel_Z_RAW = (int16_t)((rx_data[4] << 8) | rx_data[5]);
    temp = (int16_t)((rx_data[6] << 8) | rx_data[7]);
    data->Gyro_X_RAW = (int16_t)((rx_data[8] << 8) | rx_data[9]);
    data->Gyro_Y_RAW = (int16_t)((rx_data[10] << 8) | rx_data[11]);
    data->Gyro_Z_RAW = (int16_t)((rx_data[12] << 8) | rx_data[13]);

    data->Ax = data->Accel_X_RAW / 16384.0;
    data->Ay = data->Accel_Y_RAW / 16384.0;
    data->Az = data->Accel_Z_RAW / MPU6050_ACCEL_Z_CORRECTOR;
    data->Temperature = (float)(temp / 340.0 + 36.53);
    data->Gx = data->Gyro_X_RAW / 131.0;
    data->Gy = data->Gyro_Y_RAW / 131.0;
    data->Gz = data->Gyro_Z_RAW / 131.0 - 4.0;

    if((data->Gz > -1.0) && (data->Gz < 1.0))
    {
        data->Gz = 0.0;
    }

    if(last_update_ms == 0U)
    {
        dt = MPU6050_DEFAULT_DT;
    }
    else
    {
        dt = (double)(uint32_t)(now_ms - last_update_ms) / 1000.0;
        if(dt <= 0.0)
        {
            dt = MPU6050_DEFAULT_DT;
        }
    }
    last_update_ms = now_ms;

    roll_sqrt = sqrt((double)data->Accel_X_RAW * data->Accel_X_RAW + (double)data->Accel_Z_RAW * data->Accel_Z_RAW);
    if(roll_sqrt != 0.0)
    {
        roll = atan(data->Accel_Y_RAW / roll_sqrt) * MPU6050_RAD_TO_DEG;
    }
    else
    {
        roll = 0.0;
    }

    pitch = atan2(-data->Accel_X_RAW, data->Accel_Z_RAW) * MPU6050_RAD_TO_DEG;
    if(((pitch < -90.0) && (data->KalmanAngleY > 90.0)) || ((pitch > 90.0) && (data->KalmanAngleY < -90.0)))
    {
        kalman_y.angle = pitch;
        data->KalmanAngleY = pitch;
    }
    else
    {
        data->KalmanAngleY = Mpu6050_KalmanGetAngle(&kalman_y, pitch, data->Gy, dt);
    }

    if(fabs(data->KalmanAngleY) > 90.0)
    {
        data->Gx = -data->Gx;
    }

    data->KalmanAngleX = Mpu6050_KalmanGetAngle(&kalman_x, roll, data->Gx, dt);
    yaw_angle += data->Gz * dt;
    data->KalmanAngleZ = yaw_angle;

    return 0U;
}
