#ifndef BALANCE_APP_H
#define BALANCE_APP_H

#include <stdint.h>

void Balance_App_Init(void);
void Balance_App_Task(void);
void Balance_App_Start(float kp, float kd);
void Balance_App_StartCurrent(void);
void Balance_App_Stop(void);
void Balance_App_SetSpeedLoop(float speed_kp, float speed_ki);
void Balance_App_SetTurn(int16_t turn_output);
void Balance_App_SetTurnKp(float turn_kp);
void Balance_App_SetMoveTarget(float move_target);
void Balance_App_ResetPosition(void);
void Balance_App_SetZeroCenti(int32_t zero_centi);
uint8_t Balance_App_IsRunning(void);
int32_t Balance_App_GetAngleCenti(void);
int32_t Balance_App_GetErrorCenti(void);
int32_t Balance_App_GetZeroCenti(void);
int32_t Balance_App_GetTargetCenti(void);
int32_t Balance_App_GetRateCentiPerSecond(void);
int32_t Balance_App_GetOutputCenti(void);
int32_t Balance_App_GetTurnOutputCenti(void);
int32_t Balance_App_GetTurnTargetCenti(void);
int32_t Balance_App_GetTurnRateCentiPerSecond(void);
int32_t Balance_App_GetHeadingErrorCenti(void);
int32_t Balance_App_GetTurnKpMilli(void);
int32_t Balance_App_GetSpeedFeedbackCenti(void);
int32_t Balance_App_GetMoveTargetCenti(void);
int32_t Balance_App_GetSpeedIntegralCenti(void);
int32_t Balance_App_GetSpeedOutputCenti(void);
int32_t Balance_App_GetKpMilli(void);
int32_t Balance_App_GetKdMilli(void);
int32_t Balance_App_GetSpeedKpMilli(void);
int32_t Balance_App_GetSpeedKiMilli(void);

#endif




