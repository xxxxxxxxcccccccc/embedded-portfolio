#include "mq2_app.h"

#include "adc_app.h"
#include "helmet_alarm_config.h"

static mq2_app_data_t mq2_latest;

static uint8_t mq2_app_raw_to_percent(uint16_t raw)
{
  uint32_t percent = ((uint32_t)raw * 100UL + 2047UL) / 4095UL;

  if (percent > 100UL)
  {
    percent = 100UL;
  }

  return (uint8_t)percent;
}

void mq2_app_init(void)
{
  mq2_latest.raw = 0U;
  mq2_latest.voltage_mv = 0U;
  mq2_latest.dout_level = 0U;
  mq2_latest.concentration_percent = 0U;
  mq2_latest.threshold_percent = HELMET_ALARM_MQ2_THRESHOLD_PERCENT;
  mq2_latest.alarm = 0U;
  mq2_latest.valid = 0U;
}

void mq2_app_task(void)
{
  adc_app_data_t adc_data;

  if (adc_app_get_snapshot(&adc_data) == 0U)
  {
    return;
  }

  mq2_latest.raw = adc_data.mq2_raw;
  mq2_latest.voltage_mv = adc_app_raw_to_mv(adc_data.mq2_raw);
  mq2_latest.dout_level = adc_data.mq2_dout_level;
  mq2_latest.concentration_percent = mq2_app_raw_to_percent(adc_data.mq2_raw);
  mq2_latest.threshold_percent = HELMET_ALARM_MQ2_THRESHOLD_PERCENT;
  mq2_latest.alarm = (mq2_latest.concentration_percent >= mq2_latest.threshold_percent) ? 1U : 0U;
  mq2_latest.valid = 1U;
}

uint8_t mq2_app_get_snapshot(mq2_app_data_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = mq2_latest;
  return mq2_latest.valid;
}
