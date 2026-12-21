#ifndef ENCODER_DRIVER_H
#define ENCODER_DRIVER_H

#include <stdint.h>

void Encoder_Driver_Init(void);
int16_t Encoder_Driver_ReadLeftDelta(void);
int16_t Encoder_Driver_ReadRightDelta(void);
void Encoder_Driver_ResetCounters(void);
uint16_t Encoder_Driver_GetLeftRawCounter(void);
uint16_t Encoder_Driver_GetRightRawCounter(void);
uint8_t Encoder_Driver_GetLeftPinState(void);
uint8_t Encoder_Driver_GetRightPinState(void);

#endif
