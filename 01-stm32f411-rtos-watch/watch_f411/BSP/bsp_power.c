#include "bsp_power.h"
#include "main.h"
#include "adc.h"
#include "stm32f4xx_it.h"
#include <stddef.h>

extern TIM_HandleTypeDef htim2;

#define BATTERY_ADC_TIMEOUT_MS 5U
#define BATTERY_ADC_REF_MV 3300U
#define BATTERY_ADC_FULL_SCALE 4096U

volatile uint32_t g_stop_resume_hclk_hz;
volatile uint32_t g_stop_last_pending_exception;
volatile uint32_t g_stop_waiting_for_irq; // 进入 WFI 前为 1，返回后清零。

bsp_power_stop_result_t bsp_power_stop_once(uint32_t starting_edges)
{
  uint32_t systick_control;
  uint32_t systick_pending;
  uint32_t wake_pending;
  uint32_t wake_clock;

  __disable_irq();
  g_stop_last_pending_exception = 0U;
  if ((g_key2_exti_count != starting_edges) ||
      (__HAL_GPIO_EXTI_GET_IT(KEY2_Pin) != 0U) ||
      (HAL_GPIO_ReadPin(KEY2_GPIO_Port, KEY2_Pin) == GPIO_PIN_SET))
  {
    __enable_irq();
    return BSP_POWER_STOP_KEY2_BEFORE_SLEEP;
  }

  systick_control = SysTick->CTRL;
  SysTick->CTRL = systick_control & ~(SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_TICKINT_Msk);
  systick_pending = SCB->ICSR & SCB_ICSR_PENDSTSET_Msk;
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
  HAL_SuspendTick();
  __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);
  HAL_NVIC_ClearPendingIRQ(TIM2_IRQn);

  // PRIMASK 保留 EXTI 唤醒能力，延后其 ISR 直到读取挂起位。
  g_stop_waiting_for_irq = 1U;
  __DSB();
  HAL_PWR_EnterSTOPMode(PWR_MAINREGULATOR_ON, PWR_STOPENTRY_WFI);
  // 同时取两路挂起位，避免 IRQ 清标志或两次读取时刻不同。
  wake_pending = EXTI->PR;
  wake_clock = __HAL_RCC_GET_SYSCLK_SOURCE();
  g_stop_last_pending_exception =
      (SCB->ICSR & SCB_ICSR_VECTPENDING_Msk) >> SCB_ICSR_VECTPENDING_Pos;
  g_stop_waiting_for_irq = 0U;
  __enable_irq();

  if (wake_clock == RCC_SYSCLKSOURCE_STATUS_HSI)
  {
    // 先恢复 HAL 超时基准，再用原来的时钟配置切回 PLL。
    SystemCoreClockUpdate();
    if (HAL_InitTick(TICK_INT_PRIORITY) != HAL_OK)
    {
      Error_Handler();
    }
    SystemClock_Config();
    g_stop_resume_hclk_hz = HAL_RCC_GetHCLKFreq();
  }
  else
  {
    HAL_ResumeTick();
  }

  SysTick->CTRL = systick_control;
  if (systick_pending != 0U)
  {
    // 保留暂停前已经到期的一拍，睡眠期间的时间不计入任务节拍。
    SCB->ICSR = SCB_ICSR_PENDSTSET_Msk;
  }

  if (wake_clock != RCC_SYSCLKSOURCE_STATUS_HSI)
  {
    return (wake_pending & KEY2_Pin) != 0U ? BSP_POWER_STOP_KEY2_BEFORE_SLEEP : BSP_POWER_STOP_SKIPPED;
  }
  if ((wake_pending & KEY2_Pin) != 0U)
  {
    return BSP_POWER_STOP_WAKE_KEY2;
  }
  if ((wake_pending & RTC_EXTI_LINE_WAKEUPTIMER_EVENT) != 0U)
  {
    return BSP_POWER_STOP_WAKE_RTC;
  }
  return BSP_POWER_STOP_WAKE_OTHER;
}

void bsp_power_release_hold(void)
{
  HAL_GPIO_WritePin(POWER_HOLD_GPIO_Port, POWER_HOLD_Pin, GPIO_PIN_RESET);
}

uint8_t bsp_power_read_battery(bsp_power_battery_sample_t *sample)
{
  HAL_StatusTypeDef conversion;
  HAL_StatusTypeDef stopped;
  uint32_t raw = 0U;

  if ((sample == NULL) || (HAL_ADC_Start(&hadc1) != HAL_OK))
  {
    return 0U;
  }

  conversion = HAL_ADC_PollForConversion(&hadc1, BATTERY_ADC_TIMEOUT_MS);
  if (conversion == HAL_OK)
  {
    raw = HAL_ADC_GetValue(&hadc1);
  }
  stopped = HAL_ADC_Stop(&hadc1);
  if ((conversion != HAL_OK) || (stopped != HAL_OK) || (raw >= BATTERY_ADC_FULL_SCALE))
  {
    return 0U;
  }

  // BAT_DET 是 BAT 的一半，3300 mV 为首轮使用的标称参考电压。
  sample->adc_counts = (uint16_t)raw;
  sample->millivolts = (uint16_t)((raw * 2U * BATTERY_ADC_REF_MV + BATTERY_ADC_FULL_SCALE / 2U) /
                                 BATTERY_ADC_FULL_SCALE);
  return 1U;
}
