#include "ws_protocol_app.h"

#include "dht11_app.h"
#include "gps_app.h"
#include "helmet_alarm_config.h"
#include "main.h"
#include "max30102_app.h"
#include "mpu6050_app.h"
#include "mq2_app.h"
#include "uart_app.h"
#include "ws_protocol.h"
#include <stdio.h>

#define WS_PROTOCOL_APP_DHT11_REPORT_INTERVAL_MS 2000U
#define WS_PROTOCOL_APP_GPS_REPORT_INTERVAL_MS 1000U
#define WS_PROTOCOL_APP_MQ2_REPORT_INTERVAL_MS 1000U
#define WS_PROTOCOL_APP_MPU6050_REPORT_INTERVAL_MS 200U

typedef struct
{
  void (*max30102_set_enable)(uint8_t enable);
  void (*max30102_start_measure)(void);
  void (*mpu6050_set_enable)(uint8_t enable);
} ws_protocol_app_bindings_t;

static ws_protocol_t ws_protocol;
static ws_protocol_app_bindings_t ws_protocol_app_bindings;
static uint8_t ws_protocol_app_mpu6050_report_enabled;
static uint32_t ws_protocol_app_dht11_last_report_ms;
static uint32_t ws_protocol_app_gps_last_report_ms;
static uint32_t ws_protocol_app_mq2_last_report_ms;
static uint32_t ws_protocol_app_mpu6050_last_report_ms;

static void ws_protocol_app_on_command(ws_protocol_command_t command, void *user_context)
{
  ws_protocol_app_bindings_t *bindings = (ws_protocol_app_bindings_t *)user_context;

  if (bindings == 0)
  {
    return;
  }

  switch (command)
  {
    case WS_PROTOCOL_COMMAND_MAX30102_ON:
      if (bindings->max30102_set_enable != 0)
      {
        bindings->max30102_set_enable(1U);
      }
      break;

    case WS_PROTOCOL_COMMAND_MAX30102_OFF:
      if (bindings->max30102_set_enable != 0)
      {
        bindings->max30102_set_enable(0U);
      }
      break;

    case WS_PROTOCOL_COMMAND_SPO2_MEASURE:
      if (bindings->max30102_start_measure != 0)
      {
        bindings->max30102_start_measure();
      }
      break;

    case WS_PROTOCOL_COMMAND_MPU6050_ON:
      if (bindings->mpu6050_set_enable != 0)
      {
        bindings->mpu6050_set_enable(1U);
      }
      break;

    case WS_PROTOCOL_COMMAND_MPU6050_OFF:
      if (bindings->mpu6050_set_enable != 0)
      {
        bindings->mpu6050_set_enable(0U);
      }
      break;

    default:
      break;
  }
}

/*
 * Replace these two example functions with real hardware calls, for example:
 *   max30102_app_set_enable(enable);
 *   mpu6050_app_set_enable(enable);
 */
static void ws_protocol_app_example_max30102_set_enable(uint8_t enable)
{
  (void)enable;
}

void ws_protocol_app_start_spo2_measure(void)
{
  max30102_app_start_measure();
  Uart_M100P_SendString("SPO2_STATUS=MEASURING\r\n");
}

static void ws_protocol_app_mpu6050_set_enable(uint8_t enable)
{
  ws_protocol_app_mpu6050_report_enabled = enable ? 1U : 0U;
  ws_protocol_app_mpu6050_last_report_ms = 0U;
  Uart_M100P_SendString(enable ? "MPU6050_STATUS=ON\r\n" : "MPU6050_STATUS=OFF\r\n");
}

void ws_protocol_app_init(void)
{
  ws_protocol_init(&ws_protocol);

  ws_protocol_app_bindings.max30102_set_enable = ws_protocol_app_example_max30102_set_enable;
  ws_protocol_app_bindings.max30102_start_measure = ws_protocol_app_start_spo2_measure;
  ws_protocol_app_bindings.mpu6050_set_enable = ws_protocol_app_mpu6050_set_enable;
  ws_protocol_app_mpu6050_report_enabled = 0U;
  ws_protocol_app_dht11_last_report_ms = 0U;
  ws_protocol_app_gps_last_report_ms = 0U;
  ws_protocol_app_mq2_last_report_ms = 0U;
  ws_protocol_app_mpu6050_last_report_ms = 0U;

  ws_protocol_set_callback(&ws_protocol,
                           ws_protocol_app_on_command,
                           &ws_protocol_app_bindings);
}

void ws_protocol_app_parse_buffer(const uint8_t *buffer, uint16_t length)
{
  (void)ws_protocol_parse(&ws_protocol, buffer, length);
}

static void ws_protocol_app_report_spo2_if_ready(void)
{
  max30102_measure_result_t result;
  char message[128];
  uint8_t alarm;

  if (max30102_app_take_measure_report(&result) == 0U)
  {
    return;
  }

  alarm = ((result.valid != 0U) &&
           (result.spo2 <= HELMET_ALARM_SPO2_LOW_PERCENT)) ? 1U : 0U;

  (void)snprintf(message,
                 sizeof(message),
                 "SPO2=%u,HR=%u,FINGER=%u,VALID=%u,STATE=%u,LOW=%u,HIGH=%u,ALARM=%u\r\n",
                 result.spo2,
                 result.heart_rate,
                 result.finger_detected,
                 result.valid,
                 (unsigned int)result.state,
                 HELMET_ALARM_SPO2_LOW_PERCENT,
                 HELMET_ALARM_SPO2_HIGH_PERCENT,
                 alarm);

  Uart_M100P_SendString(message);
}

static void ws_protocol_app_report_dht11(uint32_t now)
{
  dht11_app_data_t dht11;
  char message[96];
  uint8_t valid;

  if ((uint32_t)(now - ws_protocol_app_dht11_last_report_ms) < WS_PROTOCOL_APP_DHT11_REPORT_INTERVAL_MS)
  {
    return;
  }

  ws_protocol_app_dht11_last_report_ms = now;
  (void)dht11_app_get_snapshot(&dht11);
  valid = ((dht11.valid != 0U) && (dht11.status == DHT11_STATUS_OK)) ? 1U : 0U;

  (void)snprintf(message,
                 sizeof(message),
                 "DHT11=1,VALID=%u,TEMP=%d,HUM=%d,ST=%u\r\n",
                 valid,
                 dht11.temperature_x10,
                 dht11.humidity_x10,
                 (unsigned int)dht11.status);

  Uart_M100P_SendString(message);
}

static void ws_protocol_app_report_gps(uint32_t now)
{
  gps_app_data_t gps;
  char message[128];

  if ((uint32_t)(now - ws_protocol_app_gps_last_report_ms) < WS_PROTOCOL_APP_GPS_REPORT_INTERVAL_MS)
  {
    return;
  }

  ws_protocol_app_gps_last_report_ms = now;
  (void)gps_app_get_snapshot(&gps);
  (void)snprintf(message,
                 sizeof(message),
                 "GPS=1,VALID=%u,FIX=%u,SAT=%u,LAT=%ld,LON=%ld,AGE=%lu\r\n",
                 gps.valid,
                 gps.fix_valid,
                 gps.satellites,
                 (long)gps.latitude_x1e7,
                 (long)gps.longitude_x1e7,
                 (unsigned long)(now - gps.last_update_ms));

  Uart_M100P_SendString(message);
}
static void ws_protocol_app_report_mq2(uint32_t now)
{
  mq2_app_data_t mq2;
  char message[112];

  if ((uint32_t)(now - ws_protocol_app_mq2_last_report_ms) < WS_PROTOCOL_APP_MQ2_REPORT_INTERVAL_MS)
  {
    return;
  }

  ws_protocol_app_mq2_last_report_ms = now;
  (void)mq2_app_get_snapshot(&mq2);
  (void)snprintf(message,
                 sizeof(message),
                 "MQ2=1,VALID=%u,RAW=%u,MV=%u,DO=%u,CONC=%u,TH=%u,ALARM=%u\r\n",
                 mq2.valid,
                 mq2.raw,
                 mq2.voltage_mv,
                 mq2.dout_level,
                 mq2.concentration_percent,
                 mq2.threshold_percent,
                 mq2.alarm);

  Uart_M100P_SendString(message);
}

static void ws_protocol_app_report_mpu6050(uint32_t now)
{
  mpu6050_app_data_t mpu6050;
  char message[200];

  if (ws_protocol_app_mpu6050_report_enabled == 0U)
  {
    return;
  }

  if ((uint32_t)(now - ws_protocol_app_mpu6050_last_report_ms) < WS_PROTOCOL_APP_MPU6050_REPORT_INTERVAL_MS)
  {
    return;
  }

  ws_protocol_app_mpu6050_last_report_ms = now;
  (void)mpu6050_app_get_snapshot(&mpu6050);
  (void)snprintf(message,
                 sizeof(message),
                 "MPU6050=1,VALID=%u,FALL=%u,AX=%d,AY=%d,AZ=%d,GX=%d,GY=%d,GZ=%d,ROLL=%d,PITCH=%d,YAW=%d,TEMP=%d,ST=%u\r\n",
                 mpu6050.valid,
                 mpu6050.fall_detected,
                 mpu6050.ax_mg,
                 mpu6050.ay_mg,
                 mpu6050.az_mg,
                 mpu6050.gx_dps,
                 mpu6050.gy_dps,
                 mpu6050.gz_dps,
                 mpu6050.angle_x_x10,
                 mpu6050.angle_y_x10,
                 mpu6050.angle_z_x10,
                 mpu6050.temperature_x10,
                 (unsigned int)mpu6050.status);

  Uart_M100P_SendString(message);
}

void ws_protocol_app_task(void)
{
  uint32_t now = HAL_GetTick();

  ws_protocol_app_report_spo2_if_ready();
  ws_protocol_app_report_dht11(now);
  ws_protocol_app_report_gps(now);
  ws_protocol_app_report_mq2(now);
  ws_protocol_app_report_mpu6050(now);
}

