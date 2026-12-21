#include "voice_app.h"

#include "helmet_alarm_config.h"
#include "main.h"
#include "max30102_app.h"
#include "mpu6050_app.h"
#include "mq2_app.h"
#include "uart_app.h"
#include "ws_protocol_app.h"
#include <stdint.h>
#include <string.h>

#define VOICE_APP_RX_BUFFER_SIZE 64U
#define VOICE_APP_COOLDOWN_MS 15000U
#define VOICE_APP_TX_MIN_INTERVAL_MS 1000U
#define VOICE_APP_REPEAT_SUPPRESS_MS 2000U
#define VOICE_APP_LAST_WORD_SIZE 16U
#define VOICE_APP_TX_FRAME_SIZE (VOICE_APP_LAST_WORD_SIZE + 2U)
#define VOICE_APP_SPO2_MAX_TX 2U
#define VOICE_APP_PEOPLE_MAX_TX 3U
#define VOICE_APP_PEOPLE_COOLDOWN_MS 5000U

typedef struct
{
  uint8_t enabled;
  uint8_t fall_latched;
  uint8_t density_latched;
  uint8_t heart_rate_latched;
  uint8_t spo2_latched;
  uint8_t spo2_tx_count;
  uint8_t people_tx_count;
  uint32_t people_cooldown_start_ms;
  max30102_measure_state_t last_measure_state;
  uint32_t last_tx_ms;
  uint32_t cooldown_start_ms;
  char last_tx_word[VOICE_APP_LAST_WORD_SIZE];
} voice_app_state_t;

static voice_app_state_t voice_state;

static uint8_t voice_app_buffer_has_text(const uint8_t *buf, uint16_t len, const char *text)
{
  uint16_t i;
  uint16_t j;
  uint16_t text_len;

  if ((buf == 0) || (text == 0))
  {
    return 0U;
  }

  text_len = (uint16_t)strlen(text);
  if ((text_len == 0U) || (len < text_len))
  {
    return 0U;
  }

  for (i = 0U; i <= (uint16_t)(len - text_len); i++)
  {
    for (j = 0U; j < text_len; j++)
    {
      if (buf[i + j] != (uint8_t)text[j])
      {
        break;
      }
    }

    if (j == text_len)
    {
      return 1U;
    }
  }

  return 0U;
}

static uint8_t voice_app_send_word(const char *word)
{
  uint32_t now;

  if (word == 0)
  {
    return 0U;
  }

  now = HAL_GetTick();
  if ((voice_state.last_tx_ms != 0U) &&
      ((uint32_t)(now - voice_state.last_tx_ms) < VOICE_APP_TX_MIN_INTERVAL_MS))
  {
    return 0U;
  }

  if ((voice_state.last_tx_word[0] != '\0') &&
      (strcmp(voice_state.last_tx_word, word) == 0) &&
      ((uint32_t)(now - voice_state.last_tx_ms) < VOICE_APP_REPEAT_SUPPRESS_MS))
  {
    return 0U;
  }

  Uart_Voice_SendString(word);

  (void)strncpy(voice_state.last_tx_word, word, VOICE_APP_LAST_WORD_SIZE - 1U);
  voice_state.last_tx_word[VOICE_APP_LAST_WORD_SIZE - 1U] = '\0';
  voice_state.last_tx_ms = now;

  return 1U;
}

static void voice_app_handle_command_buffer(const uint8_t *buf, uint16_t len)
{
  if (voice_app_buffer_has_text(buf, len, "measure") != 0U)
  {
    ws_protocol_app_start_spo2_measure();
  }

  if (voice_app_buffer_has_text(buf, len, "good") != 0U)
  {
    voice_state.enabled = 0U;
    voice_state.cooldown_start_ms = HAL_GetTick();
  }
}

static void voice_app_poll_asr_pro(void)
{
  uint8_t buf[VOICE_APP_RX_BUFFER_SIZE];
  uint16_t len;

  len = uart_app_read_asr(buf, sizeof(buf));
  if (len > 0U)
  {
    voice_app_handle_command_buffer(buf, len);
  }
}

static void voice_app_update_alert_enable(uint8_t any_alarm)
{
  if (any_alarm == 0U)
  {
    voice_state.enabled = 1U;
    voice_state.fall_latched = 0U;
    voice_state.density_latched = 0U;
    voice_state.heart_rate_latched = 0U;
    voice_state.spo2_latched = 0U;
    voice_state.spo2_tx_count = 0U;
  }
  else if ((voice_state.enabled == 0U) &&
           ((uint32_t)(HAL_GetTick() - voice_state.cooldown_start_ms) >= VOICE_APP_COOLDOWN_MS))
  {
    voice_state.enabled = 1U;
    voice_state.fall_latched = 0U;
    voice_state.density_latched = 0U;
    voice_state.heart_rate_latched = 0U;
    voice_state.spo2_latched = 0U;
    voice_state.spo2_tx_count = 0U;
  }
}

static void voice_app_check_alerts(void)
{
  mpu6050_app_data_t mpu;
  mq2_app_data_t mq2;
  max30102_measure_result_t max_result;
  uint8_t fall_alarm;
  uint8_t density_alarm;
  uint8_t heart_rate_alarm;
  uint8_t spo2_alarm;
  uint8_t any_alarm;

  (void)mpu6050_app_get_snapshot(&mpu);
  (void)mq2_app_get_snapshot(&mq2);
  (void)max30102_app_peek_measure_result(&max_result);

  fall_alarm = ((mpu.valid != 0U) && (mpu.fall_detected != 0U)) ? 1U : 0U;
  density_alarm = ((mq2.valid != 0U) && (mq2.alarm != 0U)) ? 1U : 0U;
  heart_rate_alarm = ((max_result.valid != 0U) &&
                      (max_result.state == MAX30102_MEASURE_DONE) &&
                      (max_result.heart_rate >= HELMET_ALARM_HEART_RATE_HIGH_BPM)) ? 1U : 0U;
  spo2_alarm = ((max_result.valid != 0U) &&
                (max_result.state == MAX30102_MEASURE_DONE) &&
                (max_result.spo2 <= HELMET_ALARM_SPO2_LOW_PERCENT)) ? 1U : 0U;
  any_alarm = (fall_alarm || density_alarm || heart_rate_alarm || spo2_alarm) ? 1U : 0U;

  voice_app_update_alert_enable(any_alarm);
  if (voice_state.enabled == 0U)
  {
    return;
  }

  if (fall_alarm != 0U)
  {
    if (voice_app_send_word("fall") != 0U)
    {
      voice_state.fall_latched = 1U;
    }
  }

  if (density_alarm != 0U)
  {
    if (voice_app_send_word("density") != 0U)
    {
      voice_state.density_latched = 1U;
    }
  }

  if (heart_rate_alarm != 0U)
  {
    if (voice_app_send_word("heartrate") != 0U)
    {
      voice_state.heart_rate_latched = 1U;
    }
  }

  if ((spo2_alarm != 0U) && (voice_state.spo2_tx_count < VOICE_APP_SPO2_MAX_TX))
  {
    if (voice_app_send_word("spo2") != 0U)
    {
      voice_state.spo2_latched = 1U;
      voice_state.spo2_tx_count++;
    }
  }
}

static void voice_app_check_measure_done(void)
{
  max30102_measure_result_t result;

  (void)max30102_app_peek_measure_result(&result);

  if ((voice_state.last_measure_state == MAX30102_MEASURE_RUNNING) &&
      (result.state != MAX30102_MEASURE_RUNNING))
  {
    voice_app_send_word("over");
  }

  voice_state.last_measure_state = result.state;
}

static void voice_app_check_k230(void)
{
  uint32_t now;

  if (HAL_GPIO_ReadPin(K230_PERSON_GPIO_Port, K230_PERSON_Pin) != GPIO_PIN_SET)
  {
    voice_state.people_tx_count = 0U;
    voice_state.people_cooldown_start_ms = 0U;
    return;
  }

  now = HAL_GetTick();
  if ((voice_state.people_cooldown_start_ms != 0U) &&
      ((uint32_t)(now - voice_state.people_cooldown_start_ms) < VOICE_APP_PEOPLE_COOLDOWN_MS))
  {
    return;
  }

  if (voice_state.people_tx_count >= VOICE_APP_PEOPLE_MAX_TX)
  {
    voice_state.people_cooldown_start_ms = now;
    voice_state.people_tx_count = 0U;
    return;
  }

  if (voice_app_send_word("people") != 0U)
  {
    voice_state.people_tx_count++;
    if (voice_state.people_tx_count >= VOICE_APP_PEOPLE_MAX_TX)
    {
      voice_state.people_cooldown_start_ms = now;
    }
  }
}

void voice_app_init(void)
{
  voice_state.enabled = 1U;
  voice_state.fall_latched = 0U;
  voice_state.density_latched = 0U;
  voice_state.heart_rate_latched = 0U;
  voice_state.spo2_latched = 0U;
  voice_state.spo2_tx_count = 0U;
  voice_state.people_tx_count = 0U;
  voice_state.people_cooldown_start_ms = 0U;
  voice_state.last_measure_state = MAX30102_MEASURE_IDLE;
  voice_state.last_tx_ms = 0U;
  voice_state.cooldown_start_ms = 0U;
  voice_state.last_tx_word[0] = '\0';
}

void voice_app_task(void)
{
  voice_app_poll_asr_pro();
  voice_app_check_measure_done();
  voice_app_check_alerts();
  voice_app_check_k230();
}
