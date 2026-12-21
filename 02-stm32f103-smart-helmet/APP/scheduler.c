#include "scheduler.h"

#include "adc_app.h"
#include "debug_app.h"
#include "dht11_app.h"
#include "gps_app.h"
#include "main.h"
#include "max30102_app.h"
#include "mq2_app.h"
#include "mpu6050_app.h"
#include "uart_app.h"
#include "voice_app.h"
#include "ws_protocol_app.h"

typedef struct
{
  void (*task_func)(void);
  uint32_t rate_ms;
  uint32_t last_run;
} scheduler_task_t;

static scheduler_task_t scheduler_tasks[] =
{
  {adc_app_task, 100U, 0U},
  {mq2_app_task, 100U, 0U},
  {mpu6050_app_task, 20U, 0U},
  {max30102_app_task, 40U, 0U},
  {voice_app_task, 50U, 0U},
  {gps_app_task, 200U, 0U},
  {ws_protocol_app_task, 100U, 0U},
  {dht11_app_task, 2000U, 0U},
  {debug_app_task, 1000U, 0U},
  {Uart_Relay_Task, 10U, 0U},
};

#define SCHEDULER_TASK_COUNT (sizeof(scheduler_tasks) / sizeof(scheduler_tasks[0]))

void scheduler_init(void)
{
  uint32_t index;
  uint32_t now = HAL_GetTick();

  for (index = 0U; index < SCHEDULER_TASK_COUNT; index++)
  {
    scheduler_tasks[index].last_run = now - scheduler_tasks[index].rate_ms;
  }
}

void scheduler_run(void)
{
  uint32_t index;
  uint32_t now = HAL_GetTick();

  for (index = 0U; index < SCHEDULER_TASK_COUNT; index++)
  {
    if ((uint32_t)(now - scheduler_tasks[index].last_run) >= scheduler_tasks[index].rate_ms)
    {
      scheduler_tasks[index].last_run = now;
      scheduler_tasks[index].task_func();
    }
  }
}
