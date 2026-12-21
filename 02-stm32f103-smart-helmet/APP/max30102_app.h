#ifndef __MAX30102_APP_H__
#define __MAX30102_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "max30102_driver.h"
#include <stdint.h>

typedef struct
{
  uint32_t red;
  uint32_t ir;
  uint8_t samples_read;
  uint8_t valid;
  uint8_t finger_detected;
  max30102_status_t status;
  uint32_t last_update_ms;
} max30102_app_data_t;

typedef enum
{
  MAX30102_MEASURE_IDLE = 0,
  MAX30102_MEASURE_RUNNING,
  MAX30102_MEASURE_DONE,
  MAX30102_MEASURE_NO_FINGER,
  MAX30102_MEASURE_ERROR
} max30102_measure_state_t;

typedef struct
{
  max30102_measure_state_t state;
  uint8_t valid;
  uint8_t finger_detected;
  uint8_t spo2;
  uint8_t heart_rate;
  uint16_t sample_count;
  max30102_status_t status;
} max30102_measure_result_t;

void max30102_app_init(void);
void max30102_app_task(void);
uint8_t max30102_app_get_snapshot(max30102_app_data_t *out);
max30102_status_t max30102_app_get_status(void);
void max30102_app_start_measure(void);
uint8_t max30102_app_get_measure_result(max30102_measure_result_t *out);
uint8_t max30102_app_take_measure_report(max30102_measure_result_t *out);
uint8_t max30102_app_peek_measure_result(max30102_measure_result_t *out);

#ifdef __cplusplus
}
#endif

#endif
