#include "app_pulse.h"
#include <stddef.h>
#include <string.h>
#include <math.h>

// 单个边沿允许采样误差。最终只发布 40～150 BPM，快端由相关峰再确认。
#define MIN_PERIOD_MS 370U
#define MAX_PERIOD_MS 1550U
#define SETTLE_MS 900U
#define MIN_SWING 12

typedef struct
{
  uint16_t raw[3];
  uint8_t count;
  uint8_t pos;
  int32_t baseline;
  int32_t wave;
  int32_t trend;
  int32_t envelope;
  uint32_t previous_ms;
  uint32_t first_ms;
  uint32_t edge_ms;
  uint32_t period_ms;
  int32_t last_ac;
  uint8_t armed;
  uint8_t have_edge;
  uint8_t periods;
  uint8_t bpm;
} pulse_t;

static pulse_t s_pulse;

// 20 Hz 等间隔样本，最长保留 8 秒。工作数组由传感器任务独占，不放在任务栈上。
#define GRID_MS 50U
#define WINDOW_POINTS 160U
#define FIRST_POINTS 81U
#define HALF_WIDTH 10U
#define LAG_MIN 8U
#define LAG_MAX 30U
#define QUALITY_MIN 0.75f
#define WINDOW_SWING 6
#define AGREEMENT_BPM 8

typedef struct
{
  uint16_t raw[WINDOW_POINTS];
  int16_t ac[WINDOW_POINTS - HALF_WIDTH * 2U];
  float scores[LAG_MAX + 2U];
  uint32_t cursor_ms;
  uint32_t last_check_ms;
  uint16_t previous;
  uint16_t length;
  uint8_t window_bpm;
  uint8_t candidate;
  uint8_t result;
  uint8_t initialized;
} period_window_t;

static period_window_t s_window;
// 传感器任务独占的周期复核只读诊断状态，复位时不回退序号。
static app_pulse_diag_t s_diag;
static uint32_t s_diag_wait_ms;

static void record_diag(uint32_t now_ms, app_pulse_diag_reason_t reason, uint8_t points,
                        uint16_t ac_p2p, uint16_t ac_rms_x10, uint16_t score_x1000,
                        uint8_t cross_bpm, uint8_t win_bpm, uint8_t corr_bpm, uint8_t out_bpm)
{
  s_diag.seq++;
  s_diag.tick = now_ms;
  s_diag.reason = (uint8_t)reason;
  s_diag.points = points;
  s_diag.ac_p2p = ac_p2p;
  s_diag.ac_rms_x10 = ac_rms_x10;
  s_diag.score_x1000 = score_x1000;
  s_diag.cross_bpm = cross_bpm;
  s_diag.win_bpm = win_bpm;
  s_diag.corr_bpm = corr_bpm;
  s_diag.out_bpm = out_bpm;
}

static uint16_t window_raw_p2p(void)
{
  uint16_t i;
  uint16_t low = UINT16_MAX;
  uint16_t high = 0U;
  if (s_window.length == 0U) return 0U;
  for (i = 0U; i < s_window.length; i++)
  {
    if (s_window.raw[i] > high) high = s_window.raw[i];
    if (s_window.raw[i] < low) low = s_window.raw[i];
  }
  return (uint16_t)(high - low);
}

void app_pulse_diag_get(app_pulse_diag_t *diag)
{
  if (diag == NULL) return;
  *diag = s_diag;
}

void app_pulse_diag_note_event(uint32_t now_ms, app_pulse_diag_reason_t reason)
{
  // 状态切换立刻记录；持续处于同一阻断态时按 1 秒节拍更新，避免刷爆序号。
  if (s_diag.reason != (uint8_t)reason || now_ms - s_diag.tick >= 1000U)
  {
    record_diag(now_ms, reason, (uint8_t)s_window.length, 0U, 0U, 0U,
                s_pulse.bpm, s_window.window_bpm, s_window.candidate, 0U);
  }
}

void app_pulse_diag_note_settling(uint32_t now_ms)
{
  // 门控刚因读错或长间隔重启稳定期时，保留触发原因直到进入允许估算。
  if (s_diag.reason == (uint8_t)APP_PULSE_DIAG_GAP_RESET ||
      s_diag.reason == (uint8_t)APP_PULSE_DIAG_OPT_READ_ERR ||
      s_diag.reason == (uint8_t)APP_PULSE_DIAG_ACC_READ_ERR)
  {
    return;
  }
  app_pulse_diag_note_event(now_ms, APP_PULSE_DIAG_GATE_RESET);
}

// 对称滑动均值去除缓慢漂移。只比较完整的窗口，不用边界补零凑周期。
static void remove_drift(uint16_t length)
{
  const uint16_t width = HALF_WIDTH * 2U + 1U;
  uint32_t sum = 0U;
  uint16_t i;
  for (i = 0U; i < width; i++) sum += s_window.raw[i];
  for (i = 0U; i < length; i++)
  {
    int32_t d = (int32_t)s_window.raw[i + HALF_WIDTH] - (int32_t)(sum / width);
    if (d > 32767) d = 32767;
    if (d < -32767) d = -32767;
    s_window.ac[i] = (int16_t)d;
    if (i + 1U < length)
    {
      sum -= s_window.raw[i];
      sum += s_window.raw[i + width];
    }
  }
}

static float similarity(uint16_t length, uint16_t lag, uint8_t *energy_ok)
{
  float xy = 0.0f;
  float xx = 0.0f;
  float yy = 0.0f;
  uint16_t i;
  for (i = lag; i < length; i++)
  {
    float x = s_window.ac[i];
    float y = s_window.ac[i - lag];
    xy += x * y;
    xx += x * x;
    yy += y * y;
  }
  // 拒绝接近平线的两段，避免微弱量化噪声得到很高的归一化得分。
  if (xx < 64.0f * (length - lag) || yy < 64.0f * (length - lag))
  {
    if (energy_ok != NULL) *energy_ok = 0U;
    return 0.0f;
  }
  if (energy_ok != NULL) *energy_ok = 1U;
  return xy / sqrtf(xx * yy);
}

// 弱信号的基线会缓慢移动。仅在自相关合格时，用去漂移后的窗口复核穿越间隔。
static uint8_t window_crossing(uint16_t length)
{
  uint16_t i;
  uint16_t last = 0U;
  uint16_t span = 0U;
  uint16_t count = 0U;
  uint8_t armed = 0U;
  for (i = 1U; i < length; i++)
  {
    int32_t x = s_window.ac[i];
    int32_t prev = s_window.ac[i - 1U];
    if (prev <= -WINDOW_SWING) armed = 1U;
    if (armed && prev < WINDOW_SWING && x >= WINDOW_SWING)
    {
      uint16_t tick = (uint16_t)(i * GRID_MS - (uint32_t)(x - WINDOW_SWING) * GRID_MS / (x - prev));
      uint16_t gap = tick - last;
      armed = 0U;
      if (last != 0U && gap >= MIN_PERIOD_MS && gap <= MAX_PERIOD_MS)
      {
        if (count && gap * 100U * count >= span * 80U && gap * 100U * count <= span * 120U)
        {
          span += gap;
          count++;
        }
        else
        {
          span = gap;
          count = 1U;
        }
      }
      else
      {
        count = 0U;
        span = 0U;
      }
      last = tick;
    }
  }
  // 右侧均值计算少了半个窗口，另留半个周期容纳末端不完整的脉搏。
  if (count < 3U || ((length - 1U) * GRID_MS - last) * count * 2U > span * 3U) return 0U;
  return (uint8_t)((60000U * count + span / 2U) / span);
}

// 长窗口仍含旧波形，最近一秒变平后不能继续借用旧周期。
static uint8_t recent_swing(void)
{
  uint16_t i;
  uint16_t low = UINT16_MAX;
  uint16_t high = 0U;
  for (i = s_window.length - 1000U / GRID_MS; i < s_window.length; i++)
  {
    if (s_window.raw[i] > high) high = s_window.raw[i];
    if (s_window.raw[i] < low) low = s_window.raw[i];
  }
  return high - low >= WINDOW_SWING * 2;
}

static uint8_t find_period(uint16_t *ac_p2p, uint16_t *ac_rms_x10,
                           uint16_t *score_x1000, uint8_t *any_energy)
{
  uint16_t n = s_window.length - HALF_WIDTH * 2U;
  uint16_t i;
  uint16_t lag;
  int32_t min_ac = 32767;
  int32_t max_ac = -32767;
  int32_t span;
  float sum_sq = 0.0f;
  float rms;
  float best = 0.0f;
  float *r = s_window.scores;
  uint8_t energy = 0U;

  remove_drift(n);
  for (i = 0U; i < n; i++)
  {
    int32_t v = s_window.ac[i];
    if (v < min_ac) min_ac = v;
    if (v > max_ac) max_ac = v;
    sum_sq += (float)v * (float)v;
  }
  span = max_ac - min_ac;
  if (span < 0) span = 0;
  if (span > UINT16_MAX) span = UINT16_MAX;
  *ac_p2p = (uint16_t)span;
  rms = sqrtf(sum_sq / (float)n) * 10.0f + 0.5f;
  *ac_rms_x10 = rms >= 65535.0f ? UINT16_MAX : (uint16_t)rms;

  for (lag = LAG_MIN - 1U; lag <= LAG_MAX + 1U; lag++)
  {
    uint8_t lag_ok = 0U;
    r[lag] = similarity(n, lag, &lag_ok);
    if (lag >= LAG_MIN && lag <= LAG_MAX && lag_ok != 0U) energy = 1U;
  }
  *any_energy = energy;
  for (lag = LAG_MIN; lag <= LAG_MAX; lag++)
  {
    if (r[lag] >= r[lag - 1U] && r[lag] > r[lag + 1U] && r[lag] > best)
    {
      best = r[lag];
    }
  }
  if (best <= 0.0f) *score_x1000 = 0U;
  else if (best >= 1.0f) *score_x1000 = 1000U;
  else *score_x1000 = (uint16_t)(best * 1000.0f + 0.5f);

  // 两倍周期也会出现峰值。优先选择接近最高分的第一个局部峰。
  for (lag = LAG_MIN; lag <= LAG_MAX; lag++)
  {
    if (r[lag] >= QUALITY_MIN && r[lag] >= best - 0.08f &&
        r[lag] >= r[lag - 1U] && r[lag] > r[lag + 1U])
    {
      float curvature = 2.0f * r[lag] - r[lag - 1U] - r[lag + 1U];
      float period = (float)lag;
      // 峰顶抛物线插值，减小 50 ms 网格对快心率的量化误差。
      if (curvature > 0.0001f) period += 0.5f * (r[lag + 1U] - r[lag - 1U]) / curvature;
      // 峰顶越出搜索区过多时拒绝，不能直接截成边界值。
      if (period < 7.9f || period > 30.25f) return 0U;
      if (period < LAG_MIN) period = LAG_MIN;
      if (period > LAG_MAX) period = LAG_MAX;
      return (uint8_t)(1200.0f / period + 0.5f);
    }
  }
  return 0U;
}

static uint8_t verify_period(uint32_t now, uint32_t dt, uint16_t raw, uint8_t crossing)
{
  uint8_t prev_result = s_window.result;
  uint8_t real_crossing = crossing;
  uint8_t checked = 0U;
  app_pulse_diag_reason_t mid_reason = APP_PULSE_DIAG_NONE;
  uint16_t ac_p2p = 0U;
  uint16_t ac_rms_x10 = 0U;
  uint16_t score_x1000 = 0U;
  uint8_t any_energy = 0U;

  if (!s_window.initialized)
  {
    s_window.initialized = 1U;
    s_window.cursor_ms = now;
    s_window.previous = raw;
    s_window.raw[0] = raw;
    s_window.length = 1U;
    s_window.last_check_ms = now;
    s_diag_wait_ms = now;
    record_diag(now, APP_PULSE_DIAG_WINDOW_SHORT, 1U, 0U, 0U, 0U, real_crossing, 0U, 0U, 0U);
    return 0U;
  }
  // 上层已限制时间间隔，每次只补当前两帧之间的网格点，跨 tick 回绕仍用差值。
  while (dt != 0U && now - s_window.cursor_ms >= GRID_MS)
  {
    int32_t delta = (int32_t)raw - s_window.previous;
    s_window.cursor_ms += GRID_MS;
    if (s_window.length == WINDOW_POINTS)
    {
      memmove(s_window.raw, s_window.raw + 1, (WINDOW_POINTS - 1U) * sizeof(uint16_t));
      s_window.length--;
    }
    s_window.raw[s_window.length++] =
        (uint16_t)((int32_t)raw - delta * (int32_t)(now - s_window.cursor_ms) / (int32_t)dt);
  }
  s_window.previous = raw;
  // 强信号恢复时，以实时穿越为准。两路冲突时先撤回，再等下次复核。
  if (!s_window.window_bpm && !crossing)
  {
    if (s_window.result != 0U) mid_reason = APP_PULSE_DIAG_NO_CROSSING;
    s_window.result = 0U;
  }
  if (crossing && (crossing < 40U || crossing > 152U ||
                   crossing > s_window.candidate + AGREEMENT_BPM ||
                   s_window.candidate > crossing + AGREEMENT_BPM))
  {
    if (s_window.result != 0U) mid_reason = APP_PULSE_DIAG_MISMATCH;
    s_window.result = 0U;
  }
  if (s_window.length < FIRST_POINTS)
  {
    // 窗口积累期独立节流上报，不改动 last_check_ms，保持首次复核时机与原版一致。
    if (now - s_diag_wait_ms >= 1000U)
    {
      s_diag_wait_ms = now;
      record_diag(now, APP_PULSE_DIAG_WINDOW_SHORT, (uint8_t)s_window.length,
                  window_raw_p2p(), 0U, 0U, real_crossing, 0U, 0U, 0U);
    }
  }
  else if (now - s_window.last_check_ms >= 1000U)
  {
    int32_t difference;
    checked = 1U;
    s_window.last_check_ms = now;
    s_window.candidate = find_period(&ac_p2p, &ac_rms_x10, &score_x1000, &any_energy);
    s_window.window_bpm = 0U;
    if (!crossing && s_window.candidate)
    {
      // 只补缺失的穿越证据，不用窗口结果覆盖已有的相反证据。
      s_window.window_bpm = window_crossing(s_window.length - HALF_WIDTH * 2U);
      crossing = s_window.window_bpm;
    }
    difference = (int32_t)s_window.candidate - crossing;
    if (crossing < 40U || crossing > 152U || !s_window.candidate || difference < -AGREEMENT_BPM || difference > AGREEMENT_BPM)
    {
      s_window.result = 0U;
    }
    else
    {
      uint8_t estimate = (uint8_t)((s_window.candidate + crossing + 1U) / 2U);
      int32_t change;
      if (estimate > 150U) estimate = s_window.candidate;
      change = (int32_t)estimate - s_window.result;
      // 正负变化对称取整，避免下降时长期高一个单位。
      if (s_window.result && (change > 1 || change < -1))
      {
        estimate = (uint8_t)(s_window.result + change / 2);
      }
      s_window.result = estimate;
    }
  }
  if (s_window.window_bpm && !recent_swing())
  {
    if (!checked && s_window.result != 0U) mid_reason = APP_PULSE_DIAG_FLAT_RECENT;
    s_window.result = 0U;
  }
  if (checked != 0U)
  {
    app_pulse_diag_reason_t reason;
    if (s_window.result != 0U)
    {
      reason = APP_PULSE_DIAG_OK;
    }
    else if (s_window.candidate == 0U)
    {
      reason = any_energy != 0U ? APP_PULSE_DIAG_LOW_SCORE : APP_PULSE_DIAG_LOW_ENERGY;
    }
    else if (crossing == 0U)
    {
      reason = APP_PULSE_DIAG_NO_CROSSING;
    }
    else if (crossing < 40U || crossing > 152U ||
             crossing > s_window.candidate + AGREEMENT_BPM ||
             s_window.candidate > crossing + AGREEMENT_BPM)
    {
      reason = APP_PULSE_DIAG_MISMATCH;
    }
    else
    {
      reason = APP_PULSE_DIAG_FLAT_RECENT;
    }
    record_diag(now, reason, (uint8_t)s_window.length, ac_p2p, ac_rms_x10, score_x1000,
                real_crossing, s_window.window_bpm, s_window.candidate, s_window.result);
  }
  else if (prev_result != 0U && s_window.result == 0U && mid_reason != APP_PULSE_DIAG_NONE)
  {
    record_diag(now, mid_reason, (uint8_t)s_window.length, s_diag.ac_p2p, s_diag.ac_rms_x10,
                s_diag.score_x1000, real_crossing, s_window.window_bpm, s_window.candidate, 0U);
  }
  return s_window.result;
}

void app_pulse_reset(void)
{
  memset(&s_pulse, 0, sizeof(s_pulse));
  s_window.initialized = 0U;
  s_window.window_bpm = 0U;
  s_window.candidate = 0U;
  s_window.result = 0U;
  s_window.length = 0U;
  s_diag.out_bpm = 0U;
}

static int32_t median3(void)
{
  uint16_t sorted[3];
  uint8_t i;
  for (i = 0U; i < 3U; i++)
  {
    uint8_t j = i;
    while (j > 0U && sorted[j - 1U] > s_pulse.raw[i])
    {
      sorted[j] = sorted[j - 1U];
      j--;
    }
    sorted[j] = s_pulse.raw[i];
  }
  return sorted[1];
}

static void record_crossing(uint32_t now)
{
  uint32_t interval = now - s_pulse.edge_ms;
  if (s_pulse.have_edge == 0U || interval < MIN_PERIOD_MS || interval > MAX_PERIOD_MS)
  {
    s_pulse.periods = 0U;
    s_pulse.bpm = 0U;
  }
  else if (s_pulse.periods == 0U ||
           interval * 100U < s_pulse.period_ms * 80U ||
           interval * 100U > s_pulse.period_ms * 120U)
  {
    // 周期突变时从当前间隔重新建立基线，禁止新旧节律拼接。
    s_pulse.periods = 1U;
    s_pulse.period_ms = interval;
    s_pulse.bpm = 0U;
  }
  else
  {
    s_pulse.period_ms = (s_pulse.period_ms * 2U + interval + 1U) / 3U;
    if (s_pulse.periods < 3U) s_pulse.periods++;
    if (s_pulse.periods >= 3U)
    {
      s_pulse.bpm = (uint8_t)((60000U + s_pulse.period_ms / 2U) / s_pulse.period_ms);
    }
  }
  s_pulse.have_edge = 1U;
  s_pulse.edge_ms = now;
}

uint8_t app_pulse_sample(uint32_t now_ms, uint16_t raw)
{
  uint16_t filtered;
  int32_t sample;
  int32_t ac;
  int32_t swing;
  int32_t threshold;
  uint32_t dt = now_ms - s_pulse.previous_ms;

  if (dt > APP_PULSE_MAX_GAP_MS || raw == 0U || raw == UINT16_MAX)
  {
    app_pulse_reset();
    dt = 0U;
  }
  if (raw == 0U || raw == UINT16_MAX) return 0U;
  s_pulse.previous_ms = now_ms;
  s_pulse.raw[s_pulse.pos] = raw;
  s_pulse.pos = (uint8_t)((s_pulse.pos + 1U) % 3U);
  if (s_pulse.count < 3U)
  {
    s_pulse.count++;
    if (s_pulse.count == 3U)
    {
      s_pulse.baseline = median3();
      s_pulse.first_ms = now_ms;
    }
    return 0U;
  }

  // 用实际毫秒差更新慢基线和快波形。中值抑制孤立的光学尖峰。
  sample = median3();
  s_pulse.baseline += (sample - s_pulse.baseline) * (int32_t)dt / (int32_t)(260U + dt);
  s_pulse.wave += (sample - s_pulse.baseline - s_pulse.wave) * (int32_t)dt / (int32_t)(55U + dt);
  s_pulse.trend += (s_pulse.wave - s_pulse.trend) * (int32_t)dt / (int32_t)(260U + dt);
  // 再减去慢速漂移，接触压力逐渐变化时仍能找出上下穿越。
  ac = s_pulse.wave - s_pulse.trend;
  filtered = ac > 32767 ? 65535U : (ac < -32768 ? 0U : (uint16_t)(32768 + ac));
  swing = ac < 0 ? -ac : ac;
  s_pulse.envelope += (swing - s_pulse.envelope) * (int32_t)dt / (int32_t)(500U + dt);
  threshold = s_pulse.envelope / 2;
  if (threshold < MIN_SWING) threshold = MIN_SWING;
  if (now_ms - s_pulse.first_ms < SETTLE_MS)
  {
    return verify_period(now_ms, dt, filtered, 0U);
  }

  if (s_pulse.have_edge && now_ms - s_pulse.edge_ms > MAX_PERIOD_MS)
  {
    s_pulse.have_edge = 0U;
    s_pulse.bpm = 0U;
    s_pulse.periods = 0U;
  }
  // 先越过负阈值才允许一次正向穿越，避免顶端抖动被重复计数。
  if (ac <= -threshold) s_pulse.armed = 1U;
  if (s_pulse.armed && ac >= threshold)
  {
    // 插值穿越点，避免任务调度抖动直接进入相邻周期差。
    uint32_t offset = 0U;
    s_pulse.armed = 0U;
    if (ac > s_pulse.last_ac && s_pulse.last_ac < threshold)
    {
      offset = (uint32_t)(ac - threshold) * dt / (uint32_t)(ac - s_pulse.last_ac);
    }
    record_crossing(now_ms - offset);
  }
  s_pulse.last_ac = ac;
  return verify_period(now_ms, dt, filtered, s_pulse.bpm);
}
