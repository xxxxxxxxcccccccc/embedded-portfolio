/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_compass.h"
#include "app_magnetometer.h"
#include "bsp_eeprom.h"
#include <math.h>
#include <string.h>

#define CALIBRATION_MAX_SAMPLES 96U
#define CALIBRATION_MIN_SAMPLES 16U
#define CALIBRATION_MIN_SPAN 48
#define CALIBRATION_TIMEOUT_TICKS 22000U
#define COMPASS_RADIANS_TO_DEGREES 57.2957795f
#define COMPASS_MAG_MIN_COUNTS (-2048)
#define COMPASS_MAG_MAX_COUNTS 2047
#define COMPASS_STORE_MAGIC 0x434DU
#define COMPASS_STORE_VERSION 1U
#define COMPASS_STORE_CRC_OFFSET 14U
#define COMPASS_STORE_SLOT_COUNT 2U

// 两页位于参考固件的设置和步数区域之外。
static const uint8_t s_slot_address[COMPASS_STORE_SLOT_COUNT] = {0x40U, 0x50U};

typedef struct
{
  int16_t x;
  int16_t y;
} compass_field_t;

typedef struct
{
  float center_x;
  float center_y;
  float scale_x;
  float scale_y;
} compass_calibration_t;

typedef struct
{
  int16_t min_x;
  int16_t max_x;
  int16_t min_y;
  int16_t max_y;
} compass_bounds_t;

volatile app_compass_store_status_t g_compass_store_status;

static compass_field_t s_samples[CALIBRATION_MAX_SAMPLES];
static uint8_t s_sample_count;
static uint8_t s_collecting;
static uint8_t s_calibrated;
static uint8_t s_calibration_failed;
static uint32_t s_calibration_tick;
static uint32_t s_last_sequence;
static uint16_t s_heading_deg;
static app_compass_status_t s_heading_status;
static compass_calibration_t s_calibration;
static uint8_t s_heading_dirty;
static uint8_t s_storage_scanned;
static uint8_t s_saved_slot = COMPASS_STORE_SLOT_COUNT;
static uint16_t s_saved_sequence;

static uint8_t bounds_valid(const compass_bounds_t *bounds)
{
  return (bounds->min_x >= COMPASS_MAG_MIN_COUNTS) && (bounds->max_x <= COMPASS_MAG_MAX_COUNTS) &&
         (bounds->min_y >= COMPASS_MAG_MIN_COUNTS) && (bounds->max_y <= COMPASS_MAG_MAX_COUNTS) &&
         ((int32_t)bounds->max_x - bounds->min_x >= CALIBRATION_MIN_SPAN) &&
         ((int32_t)bounds->max_y - bounds->min_y >= CALIBRATION_MIN_SPAN);
}

static void apply_bounds(const compass_bounds_t *bounds, compass_calibration_t *calibration)
{
  calibration->center_x = (float)((int32_t)bounds->min_x + bounds->max_x) * 0.5f;
  calibration->center_y = (float)((int32_t)bounds->min_y + bounds->max_y) * 0.5f;
  calibration->scale_x = 2.0f / (float)((int32_t)bounds->max_x - bounds->min_x);
  calibration->scale_y = 2.0f / (float)((int32_t)bounds->max_y - bounds->min_y);
}

static uint16_t read_u16(const uint8_t *bytes)
{
  return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static int16_t read_i16(const uint8_t *bytes)
{
  int32_t value = read_u16(bytes);
  return (int16_t)(value < 32768L ? value : value - 65536L);
}

static void write_u16(uint8_t *bytes, uint16_t value)
{
  bytes[0] = (uint8_t)value;
  bytes[1] = (uint8_t)(value >> 8);
}

static uint16_t record_crc(const uint8_t *record)
{
  uint16_t crc = 0xFFFFU;
  uint8_t i;
  uint8_t bit;

  // CRC-16/CCITT-FALSE 覆盖版本、序号和极值，排除校验字段本身。
  for (i = 0U; i < COMPASS_STORE_CRC_OFFSET; i++)
  {
    crc ^= (uint16_t)((uint16_t)record[i] << 8);
    for (bit = 0U; bit < 8U; bit++)
    {
      crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000U) != 0U ? 0x1021U : 0U));
    }
  }
  return crc;
}

static uint8_t decode_record(const uint8_t *record, compass_bounds_t *bounds)
{
  if ((read_u16(record) != COMPASS_STORE_MAGIC) ||
      (read_u16(&record[2]) != COMPASS_STORE_VERSION) ||
      (read_u16(&record[COMPASS_STORE_CRC_OFFSET]) != record_crc(record)))
  {
    return 0U;
  }
  bounds->min_x = read_i16(&record[6]);
  bounds->max_x = read_i16(&record[8]);
  bounds->min_y = read_i16(&record[10]);
  bounds->max_y = read_i16(&record[12]);
  return bounds_valid(bounds);
}

static uint8_t scan_storage(compass_bounds_t *latest)
{
  uint8_t slot;
  uint8_t record[BSP_EEPROM_PAGE_SIZE];
  compass_bounds_t bounds;

  s_saved_slot = COMPASS_STORE_SLOT_COUNT;
  s_saved_sequence = 0U;
  s_storage_scanned = bsp_eeprom_init();
  if (s_storage_scanned == 0U)
  {
    return 0U;
  }

  for (slot = 0U; slot < COMPASS_STORE_SLOT_COUNT; slot++)
  {
    if (bsp_eeprom_read_page(s_slot_address[slot], record) == 0U)
    {
      s_storage_scanned = 0U;
      continue;
    }
    if (decode_record(record, &bounds) != 0U)
    {
      uint16_t sequence = read_u16(&record[4]);
      uint16_t delta = (uint16_t)(sequence - s_saved_sequence);

      // 序号按 16 位回绕，轮换写入的两份正常记录只差一次保存。
      if ((s_saved_slot == COMPASS_STORE_SLOT_COUNT) || ((delta != 0U) && (delta < 0x8000U)))
      {
        s_saved_slot = slot;
        s_saved_sequence = sequence;
        *latest = bounds;
      }
    }
  }
  return s_saved_slot < COMPASS_STORE_SLOT_COUNT;
}

static uint8_t save_calibration(const compass_bounds_t *bounds)
{
  uint8_t record[BSP_EEPROM_PAGE_SIZE];
  uint8_t readback[BSP_EEPROM_PAGE_SIZE];
  uint8_t slot;
  uint16_t sequence;

  if (s_storage_scanned == 0U)
  {
    compass_bounds_t latest;
    scan_storage(&latest);
    if (s_storage_scanned == 0U)
    {
      g_compass_store_status = APP_COMPASS_STORE_READ_FAILED;
      return 0U;
    }
  }

  // 保留当前有效页，校准记录写断电时仍可从旧页恢复。
  slot = (s_saved_slot == 0U) ? 1U : 0U;
  sequence = (uint16_t)(s_saved_sequence + 1U);
  write_u16(record, COMPASS_STORE_MAGIC);
  write_u16(&record[2], COMPASS_STORE_VERSION);
  write_u16(&record[4], sequence);
  write_u16(&record[6], (uint16_t)bounds->min_x);
  write_u16(&record[8], (uint16_t)bounds->max_x);
  write_u16(&record[10], (uint16_t)bounds->min_y);
  write_u16(&record[12], (uint16_t)bounds->max_y);
  write_u16(&record[COMPASS_STORE_CRC_OFFSET], record_crc(record));
  if ((bsp_eeprom_write_page(s_slot_address[slot], record) == 0U) ||
      (bsp_eeprom_read_page(s_slot_address[slot], readback) == 0U) ||
      (memcmp(record, readback, sizeof(record)) != 0))
  {
    // 写入结果不确定时，下次先重读双页再决定目标页。
    s_storage_scanned = 0U;
    g_compass_store_status = APP_COMPASS_STORE_WRITE_FAILED;
    return 0U;
  }
  s_saved_slot = slot;
  s_saved_sequence = sequence;
  g_compass_store_status = APP_COMPASS_STORE_SAVED;
  return 1U;
}

void app_compass_init(void)
{
  compass_bounds_t bounds;

  s_collecting = 0U;
  s_calibration_failed = 0U;
  s_heading_dirty = 1U;
  s_calibrated = scan_storage(&bounds);
  if (s_calibrated != 0U)
  {
    apply_bounds(&bounds, &s_calibration);
  }
  if (s_storage_scanned == 0U)
  {
    g_compass_store_status = APP_COMPASS_STORE_READ_FAILED;
  }
  else
  {
    g_compass_store_status = (s_calibrated != 0U) ? APP_COMPASS_STORE_LOADED : APP_COMPASS_STORE_EMPTY;
  }
}

void app_compass_start_calibration(uint32_t now_tick)
{
  s_sample_count = 0U;
  s_collecting = 1U;
  s_calibration_failed = 0U;
  s_calibration_tick = now_tick;
}

void app_compass_cancel_calibration(void)
{
  if (s_collecting != 0U)
  {
    s_collecting = 0U;
    s_heading_dirty = 1U;
  }
}

static uint8_t octant(float x, float y)
{
  uint8_t half = 0U;

  if (y < 0.0f)
  {
    x = -x;
    y = -y;
    half = 4U;
  }
  if (x >= 0.0f)
  {
    return (uint8_t)(half + (x >= y ? 0U : 1U));
  }
  return (uint8_t)(half + (-x <= y ? 2U : 3U));
}

static uint8_t try_finish_calibration(compass_bounds_t *bounds, compass_calibration_t *trial)
{
  const compass_field_t *last = &s_samples[s_sample_count - 1U];
  float dx;
  float dy;
  uint8_t covered = 0U;
  uint8_t i;

  bounds->min_x = s_samples[0].x;
  bounds->max_x = bounds->min_x;
  bounds->min_y = s_samples[0].y;
  bounds->max_y = bounds->min_y;
  for (i = 1U; i < s_sample_count; i++)
  {
    compass_field_t sample = s_samples[i];

    bounds->min_x = sample.x < bounds->min_x ? sample.x : bounds->min_x;
    bounds->max_x = sample.x > bounds->max_x ? sample.x : bounds->max_x;
    bounds->min_y = sample.y < bounds->min_y ? sample.y : bounds->min_y;
    bounds->max_y = sample.y > bounds->max_y ? sample.y : bounds->max_y;
  }
  if (bounds_valid(bounds) == 0U)
  {
    return 0U;
  }
  apply_bounds(bounds, trial);

  // 收尾位置应接近起始方向，避免半圈和反复晃动被当成完整校准。
  dx = (float)(last->x - s_samples[0].x) * trial->scale_x;
  dy = (float)(last->y - s_samples[0].y) * trial->scale_y;
  if ((dx * dx + dy * dy) > 0.22f)
  {
    return 0U;
  }

  for (i = 0U; i < s_sample_count; i++)
  {
    float x = ((float)s_samples[i].x - trial->center_x) * trial->scale_x;
    float y = ((float)s_samples[i].y - trial->center_y) * trial->scale_y;
    float radius_sq = x * x + y * y;

    if ((radius_sq < 0.36f) || (radius_sq > 2.25f))
    {
      return 0U;
    }
    covered |= (uint8_t)(1U << octant(x, y));
  }
  return covered == 0xFFU;
}

static app_compass_status_t compute_heading(const app_magnetometer_sample_t *sample)
{
  float x = ((float)sample->x - s_calibration.center_x) * s_calibration.scale_x;
  float y = ((float)sample->y - s_calibration.center_y) * s_calibration.scale_y;
  float radius_sq = x * x + y * y;
  float degrees;

  // 校准时的水平磁场幅值约为 1，偏离过大时先停止显示方向。
  if ((radius_sq < 0.36f) || (radius_sq > 2.25f))
  {
    return APP_COMPASS_DISTURBED;
  }
  // 表盘顺时针转动时，磁航向角增加。
  degrees = atan2f(-y, x) * COMPASS_RADIANS_TO_DEGREES;
  if (degrees < 0.0f)
  {
    degrees += 360.0f;
  }
  s_heading_deg = (uint16_t)((uint32_t)(degrees + 0.5f) % 360U);
  return APP_COMPASS_READY;
}

app_compass_status_t app_compass_step(uint32_t now_tick, uint16_t *heading_deg)
{
  app_magnetometer_sample_t sample;

  if ((s_collecting != 0U) && ((now_tick - s_calibration_tick) >= CALIBRATION_TIMEOUT_TICKS))
  {
    s_collecting = 0U;
    s_calibration_failed = 1U;
    s_heading_dirty = 1U;
  }
  if (app_magnetometer_get_sample(&sample) == 0U)
  {
    return APP_COMPASS_WAIT_SAMPLE;
  }
  if (sample.level == 0U)
  {
    return APP_COMPASS_NEED_LEVEL;
  }

  if ((s_collecting != 0U) && (s_last_sequence != sample.sequence))
  {
    compass_bounds_t bounds;
    compass_calibration_t trial;

    s_last_sequence = sample.sequence;
    s_samples[s_sample_count].x = sample.x;
    s_samples[s_sample_count].y = sample.y;
    s_sample_count++;
    if ((s_sample_count >= CALIBRATION_MIN_SAMPLES) && (try_finish_calibration(&bounds, &trial) != 0U))
    {
      s_collecting = 0U;
      s_heading_dirty = 1U;
      // 有旧校准时只切换到读回通过的新记录。首次写失败仍可在 RAM 使用。
      if ((save_calibration(&bounds) != 0U) || (s_calibrated == 0U))
      {
        s_calibration = trial;
        s_calibrated = 1U;
      }
    }
    else if (s_sample_count == CALIBRATION_MAX_SAMPLES)
    {
      s_collecting = 0U;
      s_calibration_failed = 1U;
      s_heading_dirty = 1U;
    }
  }
  if (s_collecting != 0U)
  {
    return APP_COMPASS_CALIBRATING;
  }
  if (s_calibrated == 0U)
  {
    return s_calibration_failed != 0U ? APP_COMPASS_RETRY : APP_COMPASS_UNCALIBRATED;
  }
  if ((s_heading_dirty != 0U) || (s_last_sequence != sample.sequence))
  {
    s_heading_dirty = 0U;
    s_last_sequence = sample.sequence;
    s_heading_status = compute_heading(&sample);
  }
  if (s_heading_status == APP_COMPASS_READY)
  {
    *heading_deg = s_heading_deg;
  }
  return s_heading_status;
}
