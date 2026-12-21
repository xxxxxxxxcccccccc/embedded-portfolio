#include "debug_app.h"

#include "dht11_app.h"
#include "gps_app.h"
#include "max30102_app.h"
#include "mq2_app.h"
#include "mpu6050_app.h"
#include "uart_app.h"
#include <stdio.h>
#include <string.h>

static volatile uint8_t debug_mode = '3';

static uint8_t debug_app_buffer_has_text(const uint8_t *buf, uint16_t len, const char *text)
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

static void debug_app_format_x10(char *buffer, uint16_t buffer_size, int16_t value_x10)
{
  int16_t integer;
  int16_t decimal;

  if ((buffer == 0) || (buffer_size == 0U))
  {
    return;
  }

  integer = value_x10 / 10;
  decimal = value_x10 % 10;

  if (decimal < 0)
  {
    decimal = (int16_t)(0 - decimal);
  }

  (void)snprintf(buffer, buffer_size, "%d.%d", integer, decimal);
}

static void debug_app_handle_rx(const uint8_t *rx_buf, uint16_t rx_len)
{
  uint16_t i;

  if ((rx_buf == 0) || (rx_len == 0U))
  {
    return;
  }

  for (i = 0U; i < rx_len; i++)
  {
    if ((rx_buf[i] >= '1') && (rx_buf[i] <= '6'))
    {
      debug_mode = rx_buf[i];
    }
  }

  if (debug_app_buffer_has_text(rx_buf, rx_len, "UART3_NORMAL") != 0U)
  {
    Uart3_SetWorkMode(UART3_WORK_MODE_M100P);
    Uart3_Debug_SendString("\r\nUART3 M100P MODE\r\n");
  }
}

void debug_app_init(void)
{
  Uart3_RegisterDebugRxCallback(debug_app_handle_rx);
}

static void debug_app_print_dht11(char *line, uint16_t line_size)
{
  dht11_app_data_t dht11;
  char temp_text[12];
  char humi_text[12];
  uint8_t dht11_valid;

  dht11_valid = dht11_app_get_snapshot(&dht11);

  if (dht11_valid != 0U)
  {
    debug_app_format_x10(temp_text, sizeof(temp_text), dht11.temperature_x10);
    debug_app_format_x10(humi_text, sizeof(humi_text), dht11.humidity_x10);
  }
  else
  {
    (void)snprintf(temp_text, sizeof(temp_text), "--.-");
    (void)snprintf(humi_text, sizeof(humi_text), "--.-");
  }

  (void)snprintf(line, line_size,
                 "MODE=1 DHT11:T=%sC H=%s%% st=%d v=%u\r\n",
                 temp_text,
                 humi_text,
                 (int)dht11.status,
                 dht11_valid);
}

static void debug_app_print_mq2(char *line, uint16_t line_size)
{
  mq2_app_data_t mq2;
  uint8_t mq2_valid = mq2_app_get_snapshot(&mq2);

  (void)snprintf(line, line_size,
                 "MODE=2 MQ2:v=%u raw=%u mv=%u do=%u\r\n",
                 mq2_valid,
                 mq2.raw,
                 mq2.voltage_mv,
                 mq2.dout_level);
}

static void debug_app_print_mpu6050(char *line, uint16_t line_size)
{
  mpu6050_app_data_t mpu6050;
  uint8_t mpu6050_valid = mpu6050_app_get_snapshot(&mpu6050);

  (void)snprintf(line, line_size,
                 "MODE=3 MPU6050:st=%d v=%u ax=%d ay=%d az=%d gx=%d gy=%d gz=%d ang=%d,%d,%d temp=%d\r\n",
                 (int)mpu6050.status,
                 mpu6050_valid,
                 mpu6050.ax_mg,
                 mpu6050.ay_mg,
                 mpu6050.az_mg,
                 mpu6050.gx_dps,
                 mpu6050.gy_dps,
                 mpu6050.gz_dps,
                 mpu6050.angle_x_x10,
                 mpu6050.angle_y_x10,
                 mpu6050.angle_z_x10,
                 mpu6050.temperature_x10);
}

static void debug_app_print_max30102(char *line, uint16_t line_size)
{
  max30102_app_data_t max30102;
  uint8_t max30102_valid = max30102_app_get_snapshot(&max30102);

  (void)snprintf(line, line_size,
                 "MODE=4 MAX30102:st=%d v=%u red=%lu ir=%lu finger=%u n=%u\r\n",
                 (int)max30102.status,
                 max30102_valid,
                 (unsigned long)max30102.red,
                 (unsigned long)max30102.ir,
                 max30102.finger_detected,
                 max30102.samples_read);
}

static void debug_app_print_gps(char *line, uint16_t line_size)
{
  gps_app_data_t gps;
  uint8_t gps_valid = gps_app_get_snapshot(&gps);

  (void)snprintf(line, line_size,
                 "MODE=6 GPS:v=%u fix=%u sat=%u lat=%ld lon=%ld age=%lu\r\n",
                 gps_valid,
                 gps.fix_valid,
                 gps.satellites,
                 (long)gps.latitude_x1e7,
                 (long)gps.longitude_x1e7,
                 (unsigned long)(HAL_GetTick() - gps.last_update_ms));
}

static void debug_app_print_all(char *line, uint16_t line_size)
{
  dht11_app_data_t dht11;
  gps_app_data_t gps;
  max30102_app_data_t max30102;
  mq2_app_data_t mq2;
  mpu6050_app_data_t mpu6050;
  char temp_text[12];
  char humi_text[12];
  uint8_t dht11_valid;
  uint8_t gps_valid;
  uint8_t max30102_valid;
  uint8_t mq2_valid;
  uint8_t mpu6050_valid;

  dht11_valid = dht11_app_get_snapshot(&dht11);
  gps_valid = gps_app_get_snapshot(&gps);
  mq2_valid = mq2_app_get_snapshot(&mq2);
  max30102_valid = max30102_app_get_snapshot(&max30102);
  mpu6050_valid = mpu6050_app_get_snapshot(&mpu6050);

  if (dht11_valid != 0U)
  {
    debug_app_format_x10(temp_text, sizeof(temp_text), dht11.temperature_x10);
    debug_app_format_x10(humi_text, sizeof(humi_text), dht11.humidity_x10);
  }
  else
  {
    (void)snprintf(temp_text, sizeof(temp_text), "--.-");
    (void)snprintf(humi_text, sizeof(humi_text), "--.-");
  }

  (void)snprintf(line, line_size,
                 "MODE=5 DHT11:T=%sC H=%s%% st=%d v=%u | MQ2:v=%u raw=%u mv=%u do=%u | MPU:st=%d v=%u ax=%d ay=%d az=%d ang=%d,%d,%d | MAX:st=%d v=%u red=%lu ir=%lu finger=%u n=%u | GPS:v=%u fix=%u sat=%u lat=%ld lon=%ld\r\n",
                 temp_text,
                 humi_text,
                 (int)dht11.status,
                 dht11_valid,
                 mq2_valid,
                 mq2.raw,
                 mq2.voltage_mv,
                 mq2.dout_level,
                 (int)mpu6050.status,
                 mpu6050_valid,
                 mpu6050.ax_mg,
                 mpu6050.ay_mg,
                 mpu6050.az_mg,
                 mpu6050.angle_x_x10,
                 mpu6050.angle_y_x10,
                 mpu6050.angle_z_x10,
                 (int)max30102.status,
                 max30102_valid,
                 (unsigned long)max30102.red,
                 (unsigned long)max30102.ir,
                 max30102.finger_detected,
                 max30102.samples_read,
                 gps_valid,
                 gps.fix_valid,
                 gps.satellites,
                 (long)gps.latitude_x1e7,
                 (long)gps.longitude_x1e7);
}

void debug_app_task(void)
{
  char line[360];

  switch (debug_mode)
  {
    case '1':
      debug_app_print_dht11(line, sizeof(line));
      break;
    case '2':
      debug_app_print_mq2(line, sizeof(line));
      break;
    case '3':
      debug_app_print_mpu6050(line, sizeof(line));
      break;
    case '4':
      debug_app_print_max30102(line, sizeof(line));
      break;
    case '5':
      debug_app_print_all(line, sizeof(line));
      break;
    case '6':
      debug_app_print_gps(line, sizeof(line));
      break;
    default:
      debug_app_print_all(line, sizeof(line));
      break;
  }

  Uart3_Debug_SendString(line);
}
