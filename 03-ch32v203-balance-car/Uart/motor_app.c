#include "motor_app.h"

Motor_t right_motor;
Motor_t left_motor; 

void Motor_Init(void)
{
  Motor_Create(&right_motor, &htim1, TIM_CHANNEL_2, GPIOE, GPIO_PIN_9, 1); 
  Motor_Create(&left_motor, &htim1, TIM_CHANNEL_4, GPIOE, GPIO_PIN_13, 0);
}
