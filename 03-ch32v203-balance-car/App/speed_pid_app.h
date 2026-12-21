#ifndef SPEED_PID_APP_H
#define SPEED_PID_APP_H

#include <stdint.h>

void SpeedPid_App_Init(void);
void SpeedPid_App_Task(void);
void SpeedPid_App_SetTarget(int16_t left_target, int16_t right_target);
void SpeedPid_App_Stop(void);
uint8_t SpeedPid_App_GetFault(void);
void SpeedPid_App_SetEncoderDirectDebug(uint8_t enable);
void SpeedPid_App_ResetEncoderDebugCounter(void);
void SpeedPid_App_SetLeftParams(float kp, float ki, float kd);
void SpeedPid_App_SetRightParams(float kp, float ki, float kd);

int32_t SpeedPid_App_GetLeftTargetCenti(void);
int32_t SpeedPid_App_GetRightTargetCenti(void);
int32_t SpeedPid_App_GetLeftFeedbackCenti(void);
int32_t SpeedPid_App_GetRightFeedbackCenti(void);
int32_t SpeedPid_App_GetLeftOutputCenti(void);
int32_t SpeedPid_App_GetRightOutputCenti(void);
int16_t SpeedPid_App_GetLeftEncoderDelta(void);
int16_t SpeedPid_App_GetRightEncoderDelta(void);
int32_t SpeedPid_App_GetLeftEncoderTotal(void);
int32_t SpeedPid_App_GetRightEncoderTotal(void);
uint16_t SpeedPid_App_GetLeftEncoderRawCounter(void);
uint16_t SpeedPid_App_GetRightEncoderRawCounter(void);
uint8_t SpeedPid_App_GetLeftEncoderPinState(void);
uint8_t SpeedPid_App_GetRightEncoderPinState(void);
int32_t SpeedPid_App_GetLeftKpMilli(void);
int32_t SpeedPid_App_GetLeftKiMilli(void);
int32_t SpeedPid_App_GetLeftKdMilli(void);
int32_t SpeedPid_App_GetRightKpMilli(void);
int32_t SpeedPid_App_GetRightKiMilli(void);
int32_t SpeedPid_App_GetRightKdMilli(void);

#endif
