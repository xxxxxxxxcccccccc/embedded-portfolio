#include "mpu6050_app.h"

#include <stdint.h>

#include "mpu6050_driver.h"
#include "scheduler.h"
#include "uart_driver.h"

#define MPU6050_RETRY_PERIOD_MS 500U
#define MPU6050_REPORT_PERIOD_MS 100U
#define MPU6050_ENABLE_UART_REPORT 0U

static Mpu6050_Data_t mpu6050_data;
static uint8_t mpu6050_ready;
static uint32_t last_retry_ms;
static uint32_t last_report_ms;

static int32_t Mpu6050_App_ToCentiDegree(double angle)
{
    if(angle >= 0.0)
    {
        return (int32_t)(angle * 100.0 + 0.5);
    }

    return (int32_t)(angle * 100.0 - 0.5);
}

static void Mpu6050_App_TryInit(uint32_t now_ms)
{
    if(Mpu6050_Driver_Init(now_ms) == 0U)
    {
        mpu6050_ready = 1U;
        Uart_Driver_Printf("MPU6050 init OK\r\n");
    }
    else
    {
        mpu6050_ready = 0U;
        Uart_Driver_Printf("MPU6050 init failed\r\n");
    }

    last_retry_ms = now_ms;
}

void Mpu6050_App_Init(void)
{
    mpu6050_ready = 0U;
    last_retry_ms = 0U;
    last_report_ms = 0U;
    Mpu6050_App_TryInit(Scheduler_GetTickMs());
}

void Mpu6050_App_Task(void)
{
    uint32_t now_ms = Scheduler_GetTickMs();

    if(mpu6050_ready == 0U)
    {
        if((uint32_t)(now_ms - last_retry_ms) >= MPU6050_RETRY_PERIOD_MS)
        {
            Mpu6050_App_TryInit(now_ms);
        }
        return;
    }

    if(Mpu6050_Driver_ReadAll(&mpu6050_data, now_ms) != 0U)
    {
        mpu6050_ready = 0U;
        Uart_Driver_Printf("MPU6050 read failed\r\n");
        return;
    }

    if((uint32_t)(now_ms - last_report_ms) >= MPU6050_REPORT_PERIOD_MS)
    {
        last_report_ms = now_ms;
#if MPU6050_ENABLE_UART_REPORT
        Uart_Driver_Printf("{mpu}%ld,%ld,%ld\r\n",
                           (long)Mpu6050_App_ToCentiDegree(mpu6050_data.KalmanAngleX),
                           (long)Mpu6050_App_ToCentiDegree(mpu6050_data.KalmanAngleY),
                           (long)Mpu6050_App_ToCentiDegree(mpu6050_data.KalmanAngleZ));
#endif
    }
}

uint8_t Mpu6050_App_IsReady(void)
{
    return mpu6050_ready;
}

int32_t Mpu6050_App_GetYAngleCenti(void)
{
    return Mpu6050_App_ToCentiDegree(mpu6050_data.KalmanAngleY);
}

int32_t Mpu6050_App_GetZAngleCenti(void)
{
    return Mpu6050_App_ToCentiDegree(mpu6050_data.KalmanAngleZ);
}

int32_t Mpu6050_App_GetYGyroCentiPerSecond(void)
{
    return Mpu6050_App_ToCentiDegree(mpu6050_data.Gy);
}

int32_t Mpu6050_App_GetZGyroCentiPerSecond(void)
{
    return Mpu6050_App_ToCentiDegree(mpu6050_data.Gz);
}

