#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>

void Scheduler_Init(void);
void Scheduler_Run(void);
void Scheduler_TickIRQHandler(void);
uint32_t Scheduler_GetTickMs(void);

#endif
