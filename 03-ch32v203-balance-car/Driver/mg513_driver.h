#ifndef MG513_DRIVER_H
#define MG513_DRIVER_H

#include <stdint.h>

#define MG513_SPEED_MAX 1000

typedef enum
{
    MG513_MOTOR_LEFT = 0,
    MG513_MOTOR_RIGHT = 1
} Mg513_Motor_t;

void Mg513_Driver_Init(void);
void Mg513_Driver_SetStandby(uint8_t enable);
void Mg513_Driver_SetSpeed(Mg513_Motor_t motor, int16_t speed);
void Mg513_Driver_SetBothSpeed(int16_t left_speed, int16_t right_speed);
void Mg513_Driver_Stop(void);

#endif
