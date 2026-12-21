#include "mg513_driver.h"

#include "ch32v20x_conf.h"

#define MG513_PWM_PERIOD 9599U
#define MG513_PWM_MAX 9600U

#define MG513_LEFT_IN1_PIN GPIO_Pin_13
#define MG513_LEFT_IN2_PIN GPIO_Pin_14
#define MG513_LEFT_DIR_PORT GPIOB

#define MG513_RIGHT_IN1_PIN GPIO_Pin_11
#define MG513_RIGHT_IN2_PIN GPIO_Pin_10
#define MG513_RIGHT_DIR_PORT GPIOA

#define MG513_STBY_PIN GPIO_Pin_15
#define MG513_STBY_PORT GPIOB

static uint8_t mg513_initialized;

static uint16_t Mg513_Driver_SpeedToCompare(int16_t speed)
{
    int32_t value = speed;

    if(value < 0)
    {
        value = -value;
    }

    if(value > MG513_SPEED_MAX)
    {
        value = MG513_SPEED_MAX;
    }

    return (uint16_t)((value * MG513_PWM_MAX) / MG513_SPEED_MAX);
}

static void Mg513_Driver_SetDirection(GPIO_TypeDef *port, uint16_t in1_pin, uint16_t in2_pin, int16_t speed)
{
    if(speed > 0)
    {
        GPIO_SetBits(port, in1_pin);
        GPIO_ResetBits(port, in2_pin);
    }
    else if(speed < 0)
    {
        GPIO_ResetBits(port, in1_pin);
        GPIO_SetBits(port, in2_pin);
    }
    else
    {
        GPIO_ResetBits(port, in1_pin | in2_pin);
    }
}

static void Mg513_Driver_GPIO_Init(void)
{
    GPIO_InitTypeDef gpio_init = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);

    gpio_init.GPIO_Pin = GPIO_Pin_8 | GPIO_Pin_9;
    gpio_init.GPIO_Speed = GPIO_Speed_50MHz;
    gpio_init.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &gpio_init);

    gpio_init.GPIO_Pin = MG513_RIGHT_IN1_PIN | MG513_RIGHT_IN2_PIN;
    gpio_init.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOA, &gpio_init);

    gpio_init.GPIO_Pin = MG513_LEFT_IN1_PIN | MG513_LEFT_IN2_PIN | MG513_STBY_PIN;
    gpio_init.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOB, &gpio_init);
}

static void Mg513_Driver_PWM_Init(void)
{
    TIM_TimeBaseInitTypeDef tim_init = {0};
    TIM_OCInitTypeDef oc_init = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1, ENABLE);

    tim_init.TIM_Prescaler = 0U;
    tim_init.TIM_CounterMode = TIM_CounterMode_Up;
    tim_init.TIM_Period = MG513_PWM_PERIOD;
    tim_init.TIM_ClockDivision = TIM_CKD_DIV1;
    tim_init.TIM_RepetitionCounter = 0U;
    TIM_TimeBaseInit(TIM1, &tim_init);

    oc_init.TIM_OCMode = TIM_OCMode_PWM1;
    oc_init.TIM_OutputState = TIM_OutputState_Enable;
    oc_init.TIM_OutputNState = TIM_OutputNState_Disable;
    oc_init.TIM_Pulse = 0U;
    oc_init.TIM_OCPolarity = TIM_OCPolarity_High;
    oc_init.TIM_OCNPolarity = TIM_OCNPolarity_High;
    oc_init.TIM_OCIdleState = TIM_OCIdleState_Reset;
    oc_init.TIM_OCNIdleState = TIM_OCNIdleState_Reset;
    TIM_OC1Init(TIM1, &oc_init);
    TIM_OC2Init(TIM1, &oc_init);

    TIM_OC1PreloadConfig(TIM1, TIM_OCPreload_Enable);
    TIM_OC2PreloadConfig(TIM1, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(TIM1, ENABLE);
    TIM_CtrlPWMOutputs(TIM1, ENABLE);
    TIM_Cmd(TIM1, ENABLE);
}

void Mg513_Driver_Init(void)
{
    Mg513_Driver_GPIO_Init();
    Mg513_Driver_PWM_Init();
    Mg513_Driver_Stop();
    Mg513_Driver_SetStandby(0U);
    mg513_initialized = 1U;
}

void Mg513_Driver_SetStandby(uint8_t enable)
{
    if(enable != 0U)
    {
        GPIO_SetBits(MG513_STBY_PORT, MG513_STBY_PIN);
    }
    else
    {
        GPIO_ResetBits(MG513_STBY_PORT, MG513_STBY_PIN);
    }
}

void Mg513_Driver_SetSpeed(Mg513_Motor_t motor, int16_t speed)
{
    uint16_t compare = Mg513_Driver_SpeedToCompare(speed);

    if(mg513_initialized == 0U)
    {
        return;
    }

    if(motor == MG513_MOTOR_LEFT)
    {
        Mg513_Driver_SetDirection(MG513_LEFT_DIR_PORT, MG513_LEFT_IN1_PIN, MG513_LEFT_IN2_PIN, speed);
        TIM_SetCompare1(TIM1, compare);
    }
    else
    {
        Mg513_Driver_SetDirection(MG513_RIGHT_DIR_PORT, MG513_RIGHT_IN1_PIN, MG513_RIGHT_IN2_PIN, (int16_t)-speed);
        TIM_SetCompare2(TIM1, compare);
    }
}

void Mg513_Driver_SetBothSpeed(int16_t left_speed, int16_t right_speed)
{
    if((left_speed != 0) || (right_speed != 0))
    {
        Mg513_Driver_SetStandby(1U);
    }

    Mg513_Driver_SetSpeed(MG513_MOTOR_LEFT, left_speed);
    Mg513_Driver_SetSpeed(MG513_MOTOR_RIGHT, right_speed);

    if((left_speed == 0) && (right_speed == 0))
    {
        Mg513_Driver_SetStandby(0U);
    }
}

void Mg513_Driver_Stop(void)
{
    TIM_SetCompare1(TIM1, 0U);
    TIM_SetCompare2(TIM1, 0U);
    GPIO_ResetBits(MG513_LEFT_DIR_PORT, MG513_LEFT_IN1_PIN | MG513_LEFT_IN2_PIN);
    GPIO_ResetBits(MG513_RIGHT_DIR_PORT, MG513_RIGHT_IN1_PIN | MG513_RIGHT_IN2_PIN);
}
