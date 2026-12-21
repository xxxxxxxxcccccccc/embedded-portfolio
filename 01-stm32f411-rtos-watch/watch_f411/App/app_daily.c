#include "app_daily.h"
#include "bsp_clock.h"

#define RECORD_ID 0xDA370000U
#define WRIST 0x00010000U
#define QUIET 0x00020000U
#define TIMEOUT_MASK 0x000C0000U

// 每槽按序号、日期与开关、当日步数、校验字存放，校验字最后提交。
typedef struct
{
  uint32_t tag;
  uint32_t fields;
  uint32_t steps;
  uint32_t check;
} daily_record_t;

static daily_record_t s_current;
static uint8_t s_slot;
static uint32_t s_previous;
static uint32_t s_errors;
static uint8_t s_date_confirmed;
static uint8_t s_pending;

static uint32_t signature(const daily_record_t *r)
{
  uint32_t crc = 0xFFFFFFFFU;
  uint8_t word;
  for (word = 0U; word < 3U; word++)
  {
    uint8_t bit;
    crc ^= word == 0U ? r->tag : (word == 1U ? r->fields : r->steps);
    for (bit = 0U; bit < 32U; bit++)
    {
      crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
    }
  }
  return crc | 1U;
}

static uint8_t load_slot(uint8_t offset, daily_record_t *r)
{
  r->tag = bsp_clock_daily_read(offset);
  r->fields = bsp_clock_daily_read(offset + 1U);
  r->steps = bsp_clock_daily_read(offset + 2U);
  r->check = bsp_clock_daily_read(offset + 3U);
  return (r->tag & 0xFFFF0000U) == RECORD_ID && r->check == signature(r);
}

static void save(void)
{
  daily_record_t next = s_current;
  uint8_t offset = s_slot ^ 4U;
  next.tag = RECORD_ID | ((next.tag + 1U) & 0xFFFFU);
  next.check = signature(&next);
  if (!bsp_clock_daily_write(offset + 3U, 0U) ||
      !bsp_clock_daily_write(offset, next.tag) ||
      !bsp_clock_daily_write(offset + 1U, next.fields) ||
      !bsp_clock_daily_write(offset + 2U, next.steps) ||
      !bsp_clock_daily_write(offset + 3U, next.check))
  {
    s_errors++;
    s_pending = 1U;
    return;
  }
  s_current = next;
  s_slot = offset;
  s_pending = 0U;
}

void app_daily_init(void)
{
  daily_record_t second;
  uint8_t first_ok = load_slot(0U, &s_current);
  uint8_t second_ok = load_slot(4U, &second);
  s_previous = 0U;
  s_date_confirmed = 0U;
  s_pending = 0U;
  s_errors = 0U;
  s_slot = 0U;
  if (second_ok && (!first_ok || (uint16_t)(second.tag - s_current.tag) < 0x8000U))
  {
    s_current = second;
    s_slot = 4U;
  }
  else if (!first_ok)
  {
    s_current.tag = RECORD_ID;
    s_current.fields = WRIST;
    s_current.steps = 0U;
    s_current.check = 0U;
  }
}

void app_daily_date(uint8_t year, uint8_t month, uint8_t day)
{
  // 年份为 2000 年起的偏移，日期来自已校验的 RTC 快照。
  uint32_t date = ((uint32_t)year << 9) | ((uint32_t)month << 5) | day;
  if ((s_current.fields & 0xFFFFU) != date)
  {
    s_current.fields = (s_current.fields & (WRIST | QUIET | TIMEOUT_MASK)) | date;
    s_current.steps = 0U;
    s_pending = 1U;
  }
  s_date_confirmed = 1U;
  if (s_pending) save();
}

uint32_t app_daily_update(uint32_t total)
{
  // 只消费增量，日切不修改传感器任务持有的计步器。
  if (s_date_confirmed && total != s_previous)
  {
    s_current.steps += total - s_previous;
    s_previous = total;
    save();
  }
  return s_current.steps;
}

uint32_t app_daily_day_key(void)
{
  return s_date_confirmed ? s_current.fields & 0xFFFFU : 0U;
}

uint8_t app_daily_available(void)
{
  return s_date_confirmed;
}

uint8_t app_daily_wrist(void)
{
  return (s_current.fields & WRIST) != 0U;
}

uint8_t app_daily_quiet(void)
{
  return (s_current.fields & QUIET) != 0U;
}

void app_daily_preferences(uint8_t wrist, uint8_t quiet)
{
  s_current.fields = (s_current.fields & (TIMEOUT_MASK | 0xFFFFU)) | (wrist ? WRIST : 0U) | (quiet ? QUIET : 0U);
  save();
}

uint8_t app_daily_idle_seconds(void)
{
  static const uint8_t seconds[4] = {30U, 60U, 120U, 15U};
  return seconds[(s_current.fields & TIMEOUT_MASK) >> 18];
}

void app_daily_cycle_idle(void)
{
  uint32_t next = (s_current.fields + (1UL << 18)) & TIMEOUT_MASK;
  s_current.fields = (s_current.fields & ~TIMEOUT_MASK) | next;
  save();
}

uint32_t app_daily_save_errors(void)
{
  return s_errors;
}
