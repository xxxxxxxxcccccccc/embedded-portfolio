#include "encoder_driver.h"

#include "ch32v20x_conf.h"

#define ENCODER_LEFT_PORT GPIOA
#define ENCODER_LEFT_PIN_A GPIO_Pin_0
#define ENCODER_LEFT_PIN_B GPIO_Pin_1

#define ENCODER_RIGHT_PORT GPIOA
#define ENCODER_RIGHT_PIN_A GPIO_Pin_6
#define ENCODER_RIGHT_PIN_B GPIO_Pin_7

/*
 * Logical mapping:
 * - The motor channel driven by "left" commands is paired with TIM3/PA6/PA7.
 * - The motor channel driven by "right" commands is paired with TIM2/PA0/PA1.
 *
 * This mapping is based on bench feedback: O 120 0 produced movement on the
 * TIM3 encoder channel. Keep motor wiring unchanged and map feedback to the
 * motor channel that actually moves.
 */

static void Encoder_Driver_GPIO_Init(void)
{
    GPIO_InitTypeDef gpio_init = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO, ENABLE);
    GPIO_PinRemapConfig(GPIO_PartialRemap1_TIM2, DISABLE);
    GPIO_PinRemapConfig(GPIO_PartialRemap2_TIM2, DISABLE);
    GPIO_PinRemapConfig(GPIO_FullRemap_TIM2, DISABLE);
    GPIO_PinRemapConfig(GPIO_PartialRemap_TIM3, DISABLE);
    GPIO_PinRemapConfig(GPIO_FullRemap_TIM3, DISABLE);

    gpio_init.GPIO_Pin = ENCODER_LEFT_PIN_A | ENCODER_LEFT_PIN_B |
                         ENCODER_RIGHT_PIN_A | ENCODER_RIGHT_PIN_B;
    gpio_init.GPIO_Mode = GPIO_Mode_IPU;
    gpio_init.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio_init);
}

static void Encoder_Driver_TimerInit(TIM_TypeDef *timer)
{
    TIM_TimeBaseInitTypeDef tim_init = {0};
    TIM_ICInitTypeDef ic_init = {0};

    tim_init.TIM_Prescaler = 0U;
    tim_init.TIM_CounterMode = TIM_CounterMode_Up;
    tim_init.TIM_Period = 0xFFFFU;
    tim_init.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(timer, &tim_init);

    TIM_EncoderInterfaceConfig(timer,
                               TIM_EncoderMode_TI12,
                               TIM_ICPolarity_Rising,
                               TIM_ICPolarity_Rising);

    ic_init.TIM_Channel = TIM_Channel_1;
    ic_init.TIM_ICPolarity = TIM_ICPolarity_Rising;
    ic_init.TIM_ICSelection = TIM_ICSelection_DirectTI;
    ic_init.TIM_ICPrescaler = TIM_ICPSC_DIV1;
    ic_init.TIM_ICFilter = 0U;
    TIM_ICInit(timer, &ic_init);

    ic_init.TIM_Channel = TIM_Channel_2;
    TIM_ICInit(timer, &ic_init);

    TIM_SetCounter(timer, 0U);
    TIM_Cmd(timer, ENABLE);
}

void Encoder_Driver_Init(void)
{
    Encoder_Driver_GPIO_Init();

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2 | RCC_APB1Periph_TIM3, ENABLE);
    Encoder_Driver_TimerInit(TIM2);
    Encoder_Driver_TimerInit(TIM3);
}

void Encoder_Driver_ResetCounters(void)
{
    TIM_SetCounter(TIM2, 0U);
    TIM_SetCounter(TIM3, 0U);
}

int16_t Encoder_Driver_ReadLeftDelta(void)
{
    int16_t delta = (int16_t)TIM_GetCounter(TIM3);

    TIM_SetCounter(TIM3, 0U);
    return delta;
}

int16_t Encoder_Driver_ReadRightDelta(void)
{
    int16_t delta = (int16_t)TIM_GetCounter(TIM2);

    TIM_SetCounter(TIM2, 0U);
    return delta;
}

uint16_t Encoder_Driver_GetLeftRawCounter(void)
{
    return TIM_GetCounter(TIM3);
}

uint16_t Encoder_Driver_GetRightRawCounter(void)
{
    return TIM_GetCounter(TIM2);
}

uint8_t Encoder_Driver_GetLeftPinState(void)
{
    uint8_t state = 0U;

    if(GPIO_ReadInputDataBit(ENCODER_RIGHT_PORT, ENCODER_RIGHT_PIN_A) != 0U)
    {
        state |= 0x01U;
    }

    if(GPIO_ReadInputDataBit(ENCODER_RIGHT_PORT, ENCODER_RIGHT_PIN_B) != 0U)
    {
        state |= 0x02U;
    }

    return state;
}

uint8_t Encoder_Driver_GetRightPinState(void)
{
    uint8_t state = 0U;

    if(GPIO_ReadInputDataBit(ENCODER_LEFT_PORT, ENCODER_LEFT_PIN_A) != 0U)
    {
        state |= 0x01U;
    }

    if(GPIO_ReadInputDataBit(ENCODER_LEFT_PORT, ENCODER_LEFT_PIN_B) != 0U)
    {
        state |= 0x02U;
    }

    return state;
}
