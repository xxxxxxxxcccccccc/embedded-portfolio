#include "max30102_app.h"

#include "main.h"

#define MAX30102_APP_RETRY_INTERVAL_MS 1000U
#define MAX30102_APP_MAX_DRAIN_SAMPLES 8U
#define MAX30102_APP_FINGER_IR_THRESHOLD 10000UL
#define MAX30102_APP_SOFT_I2C_DELAY_US 5U
#define MAX30102_APP_MEASURE_TARGET_SAMPLES 100U
#define MAX30102_APP_MIN_VALID_SAMPLES 40U
#define MAX30102_APP_MIN_PULSE_DELTA 80UL
#define MAX30102_APP_MEASURE_TIMEOUT_MS 8000U
#define MAX30102_SCL_GPIO_Port GPIOB
#define MAX30102_SCL_Pin GPIO_PIN_12
#define MAX30102_SDA_GPIO_Port GPIOB
#define MAX30102_SDA_Pin GPIO_PIN_13

static max30102_driver_t max30102_driver;
static soft_i2c_bus_t max30102_bus;
static max30102_app_data_t max30102_latest;
static max30102_measure_result_t max30102_measure_result;
static uint32_t max30102_last_init_try_ms;
static uint32_t max30102_measure_red_min;
static uint32_t max30102_measure_red_max;
static uint32_t max30102_measure_ir_min;
static uint32_t max30102_measure_ir_max;
static uint32_t max30102_measure_red_sum;
static uint32_t max30102_measure_ir_sum;
static uint32_t max30102_measure_first_peak_ms;
static uint32_t max30102_measure_last_peak_ms;
static uint32_t max30102_measure_last_peak_value;
static uint32_t max30102_measure_start_ms;
static uint8_t max30102_measure_peak_count;
static uint8_t max30102_measure_report_pending;

static void max30102_app_reset_measure_accumulator(void)
{
  max30102_measure_red_min = 0xFFFFFFFFUL;
  max30102_measure_red_max = 0UL;
  max30102_measure_ir_min = 0xFFFFFFFFUL;
  max30102_measure_ir_max = 0UL;
  max30102_measure_red_sum = 0UL;
  max30102_measure_ir_sum = 0UL;
  max30102_measure_first_peak_ms = 0UL;
  max30102_measure_last_peak_ms = 0UL;
  max30102_measure_last_peak_value = 0UL;
  max30102_measure_start_ms = 0UL;
  max30102_measure_peak_count = 0U;
}

static uint8_t max30102_app_clamp_u8_int32(int32_t value, uint8_t min_value, uint8_t max_value)
{
  if (value < (int32_t)min_value)
  {
    return min_value;
  }

  if (value > (int32_t)max_value)
  {
    return max_value;
  }

  return (uint8_t)value;
}

static void max30102_app_measure_add_sample(const max30102_sample_t *sample)
{
  uint32_t now = HAL_GetTick();

  if (sample->red < max30102_measure_red_min)
  {
    max30102_measure_red_min = sample->red;
  }
  if (sample->red > max30102_measure_red_max)
  {
    max30102_measure_red_max = sample->red;
  }
  if (sample->ir < max30102_measure_ir_min)
  {
    max30102_measure_ir_min = sample->ir;
  }
  if (sample->ir > max30102_measure_ir_max)
  {
    max30102_measure_ir_max = sample->ir;
  }

  max30102_measure_red_sum += sample->red;
  max30102_measure_ir_sum += sample->ir;
  max30102_measure_result.sample_count++;

  if ((sample->ir > MAX30102_APP_FINGER_IR_THRESHOLD) &&
      ((max30102_measure_last_peak_value == 0UL) ||
       (sample->ir > (max30102_measure_last_peak_value + MAX30102_APP_MIN_PULSE_DELTA))))
  {
    if ((max30102_measure_last_peak_ms == 0UL) ||
        ((uint32_t)(now - max30102_measure_last_peak_ms) > 280U))
    {
      if (max30102_measure_peak_count == 0U)
      {
        max30102_measure_first_peak_ms = now;
      }

      max30102_measure_last_peak_ms = now;
      max30102_measure_peak_count++;
    }
  }

  max30102_measure_last_peak_value = sample->ir;
}

static void max30102_app_finish_measure(void)
{
  uint32_t red_dc;
  uint32_t ir_dc;
  uint32_t red_ac;
  uint32_t ir_ac;
  uint64_t ratio_x100;
  int32_t spo2_estimate;

  max30102_measure_result.status = max30102_latest.status;
  max30102_measure_result.finger_detected = (max30102_measure_ir_max > MAX30102_APP_FINGER_IR_THRESHOLD) ? 1U : 0U;

  if ((max30102_measure_result.sample_count < MAX30102_APP_MIN_VALID_SAMPLES) ||
      (max30102_measure_result.finger_detected == 0U))
  {
    max30102_measure_result.state = MAX30102_MEASURE_NO_FINGER;
    max30102_measure_result.valid = 0U;
    max30102_measure_report_pending = 1U;
    return;
  }

  red_dc = max30102_measure_red_sum / max30102_measure_result.sample_count;
  ir_dc = max30102_measure_ir_sum / max30102_measure_result.sample_count;
  red_ac = max30102_measure_red_max - max30102_measure_red_min;
  ir_ac = max30102_measure_ir_max - max30102_measure_ir_min;

  if ((red_dc == 0UL) || (ir_dc == 0UL) || (ir_ac == 0UL))
  {
    max30102_measure_result.state = MAX30102_MEASURE_ERROR;
    max30102_measure_result.valid = 0U;
    max30102_measure_report_pending = 1U;
    return;
  }

  ratio_x100 = ((uint64_t)red_ac * (uint64_t)ir_dc * 100ULL) /
               ((uint64_t)ir_ac * (uint64_t)red_dc);
  spo2_estimate = 110 - (int32_t)(25ULL * ratio_x100 / 100ULL);
  max30102_measure_result.spo2 = max30102_app_clamp_u8_int32(spo2_estimate, 70U, 100U);

  if ((max30102_measure_peak_count >= 2U) && (max30102_measure_last_peak_ms > max30102_measure_first_peak_ms))
  {
    uint32_t duration_ms = max30102_measure_last_peak_ms - max30102_measure_first_peak_ms;
    uint32_t bpm = ((uint32_t)(max30102_measure_peak_count - 1U) * 60000UL) / duration_ms;
    max30102_measure_result.heart_rate = max30102_app_clamp_u8_int32((int32_t)bpm, 40U, 180U);
  }
  else
  {
    max30102_measure_result.heart_rate = 0U;
  }

  max30102_measure_result.state = MAX30102_MEASURE_DONE;
  max30102_measure_result.valid = 1U;
  max30102_measure_report_pending = 1U;
}

void max30102_app_init(void)
{
  max30102_latest.red = 0UL;
  max30102_latest.ir = 0UL;
  max30102_latest.samples_read = 0U;
  max30102_latest.valid = 0U;
  max30102_latest.finger_detected = 0U;
  max30102_latest.last_update_ms = 0U;
  max30102_measure_result.state = MAX30102_MEASURE_IDLE;
  max30102_measure_result.valid = 0U;
  max30102_measure_result.finger_detected = 0U;
  max30102_measure_result.spo2 = 0U;
  max30102_measure_result.heart_rate = 0U;
  max30102_measure_result.sample_count = 0U;
  max30102_measure_result.status = MAX30102_STATUS_OK;
  max30102_measure_report_pending = 0U;
  max30102_app_reset_measure_accumulator();
  soft_i2c_init(&max30102_bus,
                MAX30102_SCL_GPIO_Port,
                MAX30102_SCL_Pin,
                MAX30102_SDA_GPIO_Port,
                MAX30102_SDA_Pin,
                MAX30102_APP_SOFT_I2C_DELAY_US);
  max30102_last_init_try_ms = HAL_GetTick();
  max30102_latest.status = max30102_driver_init(&max30102_driver, &max30102_bus);
}

void max30102_app_task(void)
{
  max30102_status_t status;
  max30102_sample_t sample;
  uint8_t available = 0U;
  uint8_t index;
  uint8_t read_count = 0U;

  if (max30102_latest.status != MAX30102_STATUS_OK)
  {
    if (max30102_measure_result.state == MAX30102_MEASURE_RUNNING)
    {
      max30102_measure_result.state = MAX30102_MEASURE_ERROR;
      max30102_measure_result.valid = 0U;
      max30102_measure_result.status = max30102_latest.status;
      max30102_measure_report_pending = 1U;
    }
    uint32_t now = HAL_GetTick();

    if ((uint32_t)(now - max30102_last_init_try_ms) < MAX30102_APP_RETRY_INTERVAL_MS)
    {
      return;
    }

    max30102_last_init_try_ms = now;
    max30102_latest.status = max30102_driver_init(&max30102_driver, &max30102_bus);
    return;
  }

  status = max30102_driver_get_available(&max30102_driver, &available);
  max30102_latest.status = status;
  if (status != MAX30102_STATUS_OK)
  {
    max30102_latest.valid = 0U;
    return;
  }

  if (available == 0U)
  {
    if ((max30102_measure_result.state == MAX30102_MEASURE_RUNNING) &&
        ((uint32_t)(HAL_GetTick() - max30102_measure_start_ms) > MAX30102_APP_MEASURE_TIMEOUT_MS))
    {
      max30102_app_finish_measure();
    }
    return;
  }

  if (available > MAX30102_APP_MAX_DRAIN_SAMPLES)
  {
    available = MAX30102_APP_MAX_DRAIN_SAMPLES;
  }

  for (index = 0U; index < available; index++)
  {
    status = max30102_driver_read_sample(&max30102_driver, &sample);
    if (status != MAX30102_STATUS_OK)
    {
      max30102_latest.status = status;
      max30102_latest.valid = 0U;
      return;
    }

    max30102_latest.red = sample.red;
    max30102_latest.ir = sample.ir;
    if (max30102_measure_result.state == MAX30102_MEASURE_RUNNING)
    {
      max30102_app_measure_add_sample(&sample);
    }
    read_count++;
  }

  max30102_latest.samples_read = read_count;
  max30102_latest.finger_detected = (max30102_latest.ir > MAX30102_APP_FINGER_IR_THRESHOLD) ? 1U : 0U;
  max30102_latest.valid = 1U;
  max30102_latest.last_update_ms = HAL_GetTick();

  if ((max30102_measure_result.state == MAX30102_MEASURE_RUNNING) &&
      (max30102_measure_result.sample_count >= MAX30102_APP_MEASURE_TARGET_SAMPLES))
  {
    max30102_app_finish_measure();
  }
}

uint8_t max30102_app_get_snapshot(max30102_app_data_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = max30102_latest;
  return max30102_latest.valid;
}

max30102_status_t max30102_app_get_status(void)
{
  return max30102_latest.status;
}

void max30102_app_start_measure(void)
{
  max30102_status_t status;

  if (max30102_latest.status != MAX30102_STATUS_OK)
  {
    max30102_measure_result.state = MAX30102_MEASURE_ERROR;
    max30102_measure_result.valid = 0U;
    max30102_measure_result.status = max30102_latest.status;
    max30102_measure_report_pending = 1U;
    return;
  }

  status = max30102_driver_clear_fifo(&max30102_driver);
  if (status != MAX30102_STATUS_OK)
  {
    max30102_measure_result.state = MAX30102_MEASURE_ERROR;
    max30102_measure_result.valid = 0U;
    max30102_measure_result.status = status;
    max30102_measure_report_pending = 1U;
    return;
  }

  max30102_app_reset_measure_accumulator();
  max30102_measure_result.state = MAX30102_MEASURE_RUNNING;
  max30102_measure_result.valid = 0U;
  max30102_measure_result.finger_detected = 0U;
  max30102_measure_result.spo2 = 0U;
  max30102_measure_result.heart_rate = 0U;
  max30102_measure_result.sample_count = 0U;
  max30102_measure_result.status = MAX30102_STATUS_OK;
  max30102_measure_start_ms = HAL_GetTick();
  max30102_measure_report_pending = 0U;
}

uint8_t max30102_app_get_measure_result(max30102_measure_result_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = max30102_measure_result;
  return max30102_measure_result.valid;
}

uint8_t max30102_app_take_measure_report(max30102_measure_result_t *out)
{
  if ((out == 0) || (max30102_measure_report_pending == 0U))
  {
    return 0U;
  }

  *out = max30102_measure_result;
  max30102_measure_report_pending = 0U;
  return 1U;
}

uint8_t max30102_app_peek_measure_result(max30102_measure_result_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = max30102_measure_result;
  return max30102_measure_result.valid;
}
