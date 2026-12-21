#include "adc_app.h"

#include "adc.h"
#include "main.h"
#include "stm32f1xx_hal_adc_ex.h"

#define ADC_APP_CHANNEL_COUNT 1U
#define ADC_APP_SAMPLE_GROUPS 16U
#define ADC_APP_BUFFER_SIZE (ADC_APP_CHANNEL_COUNT * ADC_APP_SAMPLE_GROUPS)
#define ADC_APP_VREF_MV 3300U
#define ADC_APP_FULL_SCALE 4095U

static volatile uint16_t adc_dma_buffer[ADC_APP_BUFFER_SIZE];
static volatile uint8_t adc_dma_ready;
static uint8_t adc_started;
static adc_app_data_t adc_latest;

void adc_app_init(void)
{
  adc_dma_ready = 0U;
  adc_started = 0U;
  adc_latest.mq2_raw = 0U;
  adc_latest.mq2_dout_level = 0U;
  adc_latest.adc_ready = 0U;

  if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma_buffer, ADC_APP_BUFFER_SIZE) != HAL_OK)
  {
    Error_Handler();
  }

  adc_started = 1U;
}

void adc_app_task(void)
{
  uint32_t mq2_sum = 0U;
  uint32_t group;

  adc_latest.mq2_dout_level = (HAL_GPIO_ReadPin(MQ2_DOUT_GPIO_Port, MQ2_DOUT_Pin) == GPIO_PIN_SET) ? 1U : 0U;

  if ((adc_started == 0U) || (adc_dma_ready == 0U))
  {
    return;
  }

  for (group = 0U; group < ADC_APP_SAMPLE_GROUPS; group++)
  {
    mq2_sum += adc_dma_buffer[group * ADC_APP_CHANNEL_COUNT];
  }

  adc_latest.mq2_raw = (uint16_t)(mq2_sum / ADC_APP_SAMPLE_GROUPS);
  adc_latest.adc_ready = 1U;
}

uint16_t adc_app_get_mq2_raw(void)
{
  return adc_latest.mq2_raw;
}

uint8_t adc_app_get_mq2_dout_level(void)
{
  return adc_latest.mq2_dout_level;
}

uint8_t adc_app_get_snapshot(adc_app_data_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = adc_latest;
  return adc_latest.adc_ready;
}

uint16_t adc_app_raw_to_mv(uint16_t raw)
{
  return (uint16_t)(((uint32_t)raw * ADC_APP_VREF_MV) / ADC_APP_FULL_SCALE);
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
  if (hadc->Instance == ADC1)
  {
    adc_dma_ready = 1U;
  }
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
  if (hadc->Instance == ADC1)
  {
    adc_dma_ready = 1U;
  }
}
