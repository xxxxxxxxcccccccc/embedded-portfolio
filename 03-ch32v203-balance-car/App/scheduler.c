#include "scheduler.h"

#include "balance_app.h"
#include "ch32v20x_conf.h"
#include "mg513_app.h"
#include "mpu6050_app.h"
#include "speed_pid_app.h"
#include "uart_app.h"

#define SCHEDULER_ENABLE_MPU6050 1U

typedef struct
{
    void (*task_func)(void);
    uint32_t rate_ms;
    uint32_t last_run_ms;
} Scheduler_Task_t;

static volatile uint32_t scheduler_tick_ms;

static Scheduler_Task_t scheduler_tasks[] =
{
    {SpeedPid_App_Task, 10U, 0U},
#if SCHEDULER_ENABLE_MPU6050
    {Mpu6050_App_Task, 10U, 0U},
    {Balance_App_Task, 10U, 0U},
#endif
    {Uart_App_Task, 10U, 0U},
};

static void Scheduler_TimebaseInit(void)
{
    TIM_TimeBaseInitTypeDef tim_init = {0};
    NVIC_InitTypeDef nvic_init = {0};

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);

    tim_init.TIM_Prescaler = (uint16_t)((SystemCoreClock / 1000000U) - 1U);
    tim_init.TIM_CounterMode = TIM_CounterMode_Up;
    tim_init.TIM_Period = 1000U - 1U;
    tim_init.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM4, &tim_init);

    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    TIM_ITConfig(TIM4, TIM_IT_Update, ENABLE);

    nvic_init.NVIC_IRQChannel = TIM4_IRQn;
    nvic_init.NVIC_IRQChannelPreemptionPriority = 2U;
    nvic_init.NVIC_IRQChannelSubPriority = 0U;
    nvic_init.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic_init);

    TIM_Cmd(TIM4, ENABLE);
}

void Scheduler_Init(void)
{
    scheduler_tick_ms = 0U;
    Scheduler_TimebaseInit();
    Uart_App_Init();
    Mg513_App_Init();
    SpeedPid_App_Init();
#if SCHEDULER_ENABLE_MPU6050
    Mpu6050_App_Init();
    Balance_App_Init();
#endif
}

void Scheduler_Run(void)
{
    uint32_t now_ms = Scheduler_GetTickMs();
    uint32_t task_count = sizeof(scheduler_tasks) / sizeof(scheduler_tasks[0]);
    uint32_t index;

    for(index = 0U; index < task_count; ++index)
    {
        if((uint32_t)(now_ms - scheduler_tasks[index].last_run_ms) >= scheduler_tasks[index].rate_ms)
        {
            scheduler_tasks[index].last_run_ms = now_ms;
            scheduler_tasks[index].task_func();
        }
    }
}

void Scheduler_TickIRQHandler(void)
{
    if(TIM_GetITStatus(TIM4, TIM_IT_Update) != RESET)
    {
        TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
        ++scheduler_tick_ms;
    }
}

uint32_t Scheduler_GetTickMs(void)
{
    return scheduler_tick_ms;
}
