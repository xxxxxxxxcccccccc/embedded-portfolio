#ifndef MG513_APP_H
#define MG513_APP_H

#include <stdint.h>

void Mg513_App_Init(void);
void Mg513_App_Task(void);
void Mg513_App_SetTestSpeed(int16_t left_speed, int16_t right_speed);
void Mg513_App_Stop(void);
int16_t Mg513_App_GetLeftTarget(void);
int16_t Mg513_App_GetRightTarget(void);
int16_t Mg513_App_GetLeftFeedback(void);
int16_t Mg513_App_GetRightFeedback(void);

#endif
