#include "gps_app.h"

#include "uart_app.h"
#include <stdlib.h>
#include <string.h>

#define GPS_APP_LINE_BUFFER_SIZE 128U
#define GPS_APP_FIELD_COUNT 16U

static char gps_line_buffer[GPS_APP_LINE_BUFFER_SIZE];
static uint16_t gps_line_index;
static gps_app_data_t gps_latest;

static uint8_t gps_app_starts_with(const char *text, const char *prefix)
{
  return (strncmp(text, prefix, strlen(prefix)) == 0) ? 1U : 0U;
}

static int32_t gps_app_coord_to_x1e7(const char *coord, const char *hemisphere)
{
  double raw;
  int32_t degrees;
  double minutes;
  double decimal_degrees;
  int32_t value;

  if ((coord == 0) || (coord[0] == '\0') || (hemisphere == 0) || (hemisphere[0] == '\0'))
  {
    return 0;
  }

  raw = atof(coord);
  degrees = (int32_t)(raw / 100.0);
  minutes = raw - ((double)degrees * 100.0);
  decimal_degrees = (double)degrees + (minutes / 60.0);
  value = (int32_t)(decimal_degrees * 10000000.0);

  if ((hemisphere[0] == 'S') || (hemisphere[0] == 'W'))
  {
    value = -value;
  }

  return value;
}

static uint8_t gps_app_split_fields(char *line, char *fields[], uint8_t max_fields)
{
  uint8_t count = 0U;
  char *cursor = line;

  while ((count < max_fields) && (cursor != 0))
  {
    fields[count++] = cursor;
    cursor = strchr(cursor, ',');
    if (cursor != 0)
    {
      *cursor = '\0';
      cursor++;
    }
  }

  return count;
}

static void gps_app_parse_rmc(char *line)
{
  char *fields[GPS_APP_FIELD_COUNT];
  uint8_t count = gps_app_split_fields(line, fields, GPS_APP_FIELD_COUNT);

  if (count < 7U)
  {
    return;
  }

  gps_latest.fix_valid = (fields[2][0] == 'A') ? 1U : 0U;
  if (gps_latest.fix_valid == 0U)
  {
    gps_latest.valid = 1U;
    gps_latest.last_update_ms = HAL_GetTick();
    return;
  }

  gps_latest.latitude_x1e7 = gps_app_coord_to_x1e7(fields[3], fields[4]);
  gps_latest.longitude_x1e7 = gps_app_coord_to_x1e7(fields[5], fields[6]);
  gps_latest.valid = 1U;
  gps_latest.last_update_ms = HAL_GetTick();
}

static void gps_app_parse_gga(char *line)
{
  char *fields[GPS_APP_FIELD_COUNT];
  uint8_t count = gps_app_split_fields(line, fields, GPS_APP_FIELD_COUNT);

  if (count < 8U)
  {
    return;
  }

  gps_latest.fix_valid = (fields[6][0] != '0') ? 1U : 0U;
  gps_latest.satellites = (uint8_t)atoi(fields[7]);

  if (gps_latest.fix_valid != 0U)
  {
    gps_latest.latitude_x1e7 = gps_app_coord_to_x1e7(fields[2], fields[3]);
    gps_latest.longitude_x1e7 = gps_app_coord_to_x1e7(fields[4], fields[5]);
  }

  gps_latest.valid = 1U;
  gps_latest.last_update_ms = HAL_GetTick();
}

static void gps_app_parse_line(char *line)
{
  char *checksum;

  if ((line == 0) || (line[0] != '$'))
  {
    return;
  }

  checksum = strchr(line, '*');
  if (checksum != 0)
  {
    *checksum = '\0';
  }

  if ((gps_app_starts_with(line, "$GPRMC") != 0U) || (gps_app_starts_with(line, "$GNRMC") != 0U))
  {
    gps_app_parse_rmc(line);
  }
  else if ((gps_app_starts_with(line, "$GPGGA") != 0U) || (gps_app_starts_with(line, "$GNGGA") != 0U))
  {
    gps_app_parse_gga(line);
  }
}

void gps_app_init(void)
{
  gps_latest.latitude_x1e7 = 0;
  gps_latest.longitude_x1e7 = 0;
  gps_latest.fix_valid = 0U;
  gps_latest.satellites = 0U;
  gps_latest.valid = 0U;
  gps_latest.last_update_ms = 0U;
  gps_line_index = 0U;
}

void gps_app_task(void)
{
  uint8_t rx_buf[64];
  uint16_t rx_len;
  uint16_t i;
  char line[GPS_APP_LINE_BUFFER_SIZE];

  rx_len = uart_app_read(&uart2_ctx, rx_buf, sizeof(rx_buf));
  for (i = 0U; i < rx_len; i++)
  {
    if (rx_buf[i] == '\n')
    {
      if (gps_line_index < GPS_APP_LINE_BUFFER_SIZE)
      {
        gps_line_buffer[gps_line_index] = '\0';
        strncpy(line, gps_line_buffer, sizeof(line) - 1U);
        line[sizeof(line) - 1U] = '\0';
        gps_app_parse_line(line);
      }
      gps_line_index = 0U;
    }
    else if (rx_buf[i] != '\r')
    {
      if (gps_line_index < (GPS_APP_LINE_BUFFER_SIZE - 1U))
      {
        gps_line_buffer[gps_line_index++] = (char)rx_buf[i];
      }
      else
      {
        gps_line_index = 0U;
      }
    }
  }
}

uint8_t gps_app_get_snapshot(gps_app_data_t *out)
{
  if (out == 0)
  {
    return 0U;
  }

  *out = gps_latest;
  return gps_latest.valid;
}
