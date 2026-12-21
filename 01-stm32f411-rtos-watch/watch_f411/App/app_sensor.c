/* SPDX-License-Identifier: GPL-3.0-only */
#include "app_sensor.h"
#include "app_em7028_capture.h"
#include "app_lvgl.h"
#include "app_magnetometer.h"
#include "app_optical_gate.h"
#include "app_pedometer.h"
#include "app_power.h"
#include "app_pulse.h"
#include "app_wrist.h"
#include "bsp_aht21.h"
#include "bsp_em7028.h"
#include "bsp_mpu6050.h"
#include "bsp_sensor_bus.h"
#include "bsp_spl06.h"
#include "cmsis_os2.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>

#define OPTICAL_SAMPLE_DELAY_TICKS 20U
#define WRIST_SAMPLE_INTERVAL_MS 100U
#define AHT21_POWER_ON_TICKS 101U
#define AHT21_CONVERSION_TICKS 90U
#define AHT21_TIMEOUT_TICKS 200U
#define AHT21_PERIOD_TICKS 2000U
#define SPL06_STARTUP_TICKS 50U
#define SPL06_POLL_TICKS 10U
#define SPL06_TIMEOUT_TICKS 200U
#define SPL06_PERIOD_TICKS 2000U
#define MPU6050_STOP_FIFO_BATCH_LIMIT 8U
#define MPU6050_FIFO_POLL_TICKS 150U // 当前内核为 1000 Hz，150 tick 约为 150 ms。

typedef enum
{
  MPU6050_ACCEL_STARTING = 0,
  MPU6050_ACCEL_SAMPLING = 1,
  MPU6050_ACCEL_PROBE_ERROR = 2,
  MPU6050_ACCEL_CONFIG_ERROR = 3
} mpu6050_accel_status_t;

typedef enum
{
  MPU6050_FIFO_NOT_STARTED = 0, // 尚未开始配置 FIFO。
  MPU6050_FIFO_RUNNING = 1, // 配置已成功，可以批读。
  MPU6050_FIFO_CONFIG_ERROR = 2, // 启动写入失败，保留原有直读路径。
  MPU6050_FIFO_RECOVERY_PENDING = 3 // 下次先清 FIFO，再恢复取样。
} mpu6050_fifo_status_t;

typedef enum
{
  AHT21_WARMING_UP,
  AHT21_IDLE,
  AHT21_CONVERTING,
  AHT21_OFFLINE
} aht21_phase_t;

typedef struct
{
  aht21_phase_t phase;
  uint32_t tick;
} aht21_sampler_t;

typedef enum
{
  SPL06_STARTING,
  SPL06_IDLE,
  SPL06_WAIT_TEMPERATURE,
  SPL06_WAIT_PRESSURE,
  SPL06_OFFLINE
} spl06_phase_t;

typedef struct
{
  spl06_phase_t phase;
  uint32_t tick;
} spl06_sampler_t;

static bsp_spl06_calibration_t s_spl06_calibration; // 工厂系数由传感器任务独占。
volatile uint32_t g_spl06_chip_id;
volatile uint32_t g_spl06_pressure_pa;
volatile uint32_t g_spl06_sample_count;
volatile uint32_t g_spl06_sample_errors;
volatile uint32_t g_spl06_sample_valid;
volatile uint32_t g_spl06_last_result;

volatile int32_t g_aht21_temperature_x10;
volatile uint32_t g_aht21_humidity_x10;
volatile uint32_t g_aht21_sample_count;
volatile uint32_t g_aht21_sample_errors;
volatile uint32_t g_aht21_sample_valid; // 最新一轮采样成功后才为 1。
volatile uint32_t g_aht21_last_result; // BSP_AHT21_*，其中 BUSY 持续到超时时才计作故障。

volatile uint32_t g_em7028_sample_status;
volatile uint32_t g_em7028_raw;
volatile uint32_t g_em7028_sample_count;
volatile uint32_t g_em7028_sample_errors;
volatile uint32_t g_em7028_stack_min_bytes;

volatile uint32_t g_mpu6050_accel_status;
volatile uint32_t g_mpu6050_sample_count;
volatile uint32_t g_mpu6050_sample_errors;
volatile int32_t g_mpu6050_accel_x;
volatile int32_t g_mpu6050_accel_y;
volatile int32_t g_mpu6050_accel_z;

volatile uint32_t g_mpu6050_fifo_status; // 采集状态码，区分配置失败和运行中失败。
volatile uint32_t g_mpu6050_fifo_bytes_before_read; // 最近成功批次读取前的 FIFO 字节数。
volatile uint32_t g_mpu6050_fifo_batch_frames; // 最近一次取出的完整帧数，错误后清零。
volatile uint32_t g_mpu6050_fifo_frame_count; // 本次启动后成功取出的累计帧数。
volatile uint32_t g_mpu6050_fifo_overflows; // 检测到溢出或满容量的累计次数。
volatile uint32_t g_mpu6050_stop_fifo_frame_count;
volatile uint32_t g_mpu6050_stop_fifo_cycles;
volatile uint32_t g_mpu6050_stop_fifo_batch_limit_hits;
volatile uint32_t g_mpu6050_fifo_io_errors; // 批读或恢复时通信失败的累计次数。
volatile int32_t g_mpu6050_fifo_x; // 最近有效批次末帧的 X 轴原始计数。
volatile int32_t g_mpu6050_fifo_y; // 最近有效批次末帧的 Y 轴原始计数。
volatile int32_t g_mpu6050_fifo_z; // 最近有效批次末帧的 Z 轴原始计数。

// 仅传感器任务持有，固定存储避免把整批解码结果放在任务栈上。
static bsp_mpu6050_fifo_batch_t s_mpu6050_fifo_batch;

// 两路计步独立记录，便于在 Watch 对照同一段走路的结果。
volatile uint32_t g_step_count; // 直读路径确认的步数，单位为步。
volatile uint32_t g_step_candidate_count; // 直读路径接受的候选峰数。
volatile int32_t g_step_motion_counts; // 直读路径的加速度波动，单位为原始计数。
volatile uint32_t g_fifo_step_count; // FIFO 路径确认的步数，单位为步。
volatile uint32_t g_fifo_step_candidate_count; // FIFO 路径接受的候选峰数。
volatile int32_t g_fifo_step_motion_counts; // FIFO 路径最近一帧的波动，单位为原始计数。

static app_pedometer_t s_direct_pedometer;
static uint8_t s_direct_steps_available;
static app_pedometer_t s_fifo_pedometer;
static uint8_t s_fifo_steps_selected;
static uint8_t s_fifo_steps_available;
static uint32_t s_fifo_sample_ms; // FIFO 下一帧的相对样本时间，跨批次累计。

volatile uint32_t g_wrist_notify_errors; // 向 GUI 发送抬腕通知失败的次数。

uint8_t app_sensor_fifo_wrist_available(void)
{
  return g_mpu6050_fifo_status == MPU6050_FIFO_RUNNING;
}

static void process_fifo_samples(const bsp_mpu6050_fifo_batch_t *batch, uint8_t check_wrist)
{
  uint8_t index;

  // 每帧参与计步，抬腕沿用 100 ms 的判定间隔。两者都用 FIFO 的样本时间。
  for (index = 0U; index < batch->frame_count; index++)
  {
    const bsp_mpu6050_accel_t *sample = &batch->frames[index];

    app_pedometer_step(&s_fifo_pedometer, sample->x, sample->y, sample->z, s_fifo_sample_ms);
    s_fifo_sample_ms += BSP_MPU6050_FIFO_SAMPLE_PERIOD_MS;
    if ((check_wrist != 0U) && ((s_fifo_sample_ms % WRIST_SAMPLE_INTERVAL_MS) == 0U))
    {
      (void)app_wrist_step(sample->x, sample->y, sample->z);
    }
  }

  taskENTER_CRITICAL();
  g_fifo_step_count = s_fifo_pedometer.step_count;
  s_fifo_steps_available = 1U;
  taskEXIT_CRITICAL();
  g_fifo_step_candidate_count = s_fifo_pedometer.candidate_count;
  g_fifo_step_motion_counts = s_fifo_pedometer.motion_counts;
}

// 每次调用只处理一批数据或一次恢复，把结果发布给 Keil Watch。
static uint8_t update_mpu6050_fifo(const bsp_soft_i2c_t *bus, uint8_t check_wrist)
{
  const bsp_mpu6050_accel_t *latest;
  bsp_mpu6050_fifo_result_t result;

  // 上批可能已读走半帧，恢复成功后让芯片继续攒新样本。
  if (g_mpu6050_fifo_status == MPU6050_FIFO_RECOVERY_PENDING)
  {
    if (bsp_mpu6050_fifo_restart(bus) != 0U)
    {
      app_wrist_reset_stream();
      g_mpu6050_fifo_status = MPU6050_FIFO_RUNNING;
    }
    else
    {
      g_mpu6050_fifo_io_errors++;
    }
    return 0U;
  }

  result = bsp_mpu6050_fifo_read(bus, &s_mpu6050_fifo_batch);
  if (result != BSP_MPU6050_FIFO_OK)
  {
    if (result == BSP_MPU6050_FIFO_OVERFLOW)
    {
      g_mpu6050_fifo_overflows++;
    }
    else
    {
      g_mpu6050_fifo_io_errors++;
    }
    // 读中途失败可能已经取走部分字节。先清 FIFO 再重新取整帧。
    // 丢帧后重新建立步频，避免把故障前后的峰拼成连续步行。
    app_pedometer_reset_stream(&s_fifo_pedometer);
    app_wrist_reset_stream();
    s_fifo_sample_ms = 0U;
    g_fifo_step_motion_counts = 0;
    g_mpu6050_fifo_batch_frames = 0U;
    g_mpu6050_fifo_status = MPU6050_FIFO_RECOVERY_PENDING;
    return 0U;
  }

  g_mpu6050_fifo_bytes_before_read = s_mpu6050_fifo_batch.bytes_before_read;
  g_mpu6050_fifo_batch_frames = s_mpu6050_fifo_batch.frame_count;
  if (s_mpu6050_fifo_batch.frame_count != 0U)
  {
    // 仅展示这批最后一帧。空批次保留上次有效的三轴值。
    latest = &s_mpu6050_fifo_batch.frames[s_mpu6050_fifo_batch.frame_count - 1U];
    g_mpu6050_fifo_x = latest->x;
    g_mpu6050_fifo_y = latest->y;
    g_mpu6050_fifo_z = latest->z;
    g_mpu6050_fifo_frame_count += s_mpu6050_fifo_batch.frame_count;
    process_fifo_samples(&s_mpu6050_fifo_batch, check_wrist);
  }
  return s_mpu6050_fifo_batch.frame_count;
}

static uint8_t service_stop_fifo(const void *context, uint8_t check_wrist)
{
  const bsp_soft_i2c_t *bus = context;
  uint8_t batch;

  if (s_fifo_steps_selected == 0U)
  {
    return 0U;
  }

  g_mpu6050_stop_fifo_cycles++;
  for (batch = 0U; batch < MPU6050_STOP_FIFO_BATCH_LIMIT; batch++)
  {
    uint8_t frames;

    if (app_power_fifo_should_continue() == 0U)
    {
      break;
    }
    frames = update_mpu6050_fifo(bus, check_wrist);
    g_mpu6050_stop_fifo_frame_count += frames;
    if ((check_wrist == 0U) && (frames != 0U))
    {
      // 跳过一段姿势样本后，下一帧重新建立姿势基线。
      app_wrist_reset_stream();
    }
    if (frames < BSP_MPU6050_FIFO_MAX_BATCH_FRAMES)
    {
      break;
    }
  }
  if (batch == MPU6050_STOP_FIFO_BATCH_LIMIT)
  {
    g_mpu6050_stop_fifo_batch_limit_hits++;
  }
  return app_sensor_fifo_wrist_available();
}

uint8_t app_sensor_get_step_count(uint32_t *count)
{
  uint8_t available;

  if (count == NULL)
  {
    return 0U;
  }

  // 有效标记与计数来自同一次发布，临界区内只读取这两个值。
  taskENTER_CRITICAL();
  available = s_fifo_steps_selected != 0U ? s_fifo_steps_available : s_direct_steps_available;
  if (available != 0U)
  {
    *count = s_fifo_steps_selected != 0U ? g_fifo_step_count : g_step_count;
  }
  taskEXIT_CRITICAL();

  return available;
}

uint8_t app_sensor_get_temperature_humidity(int16_t *temperature_x10, uint16_t *humidity_x10)
{
  uint8_t available;

  if ((temperature_x10 == NULL) || (humidity_x10 == NULL))
  {
    return 0U;
  }

  // 与传感器任务发布使用相同的临界区，避免取到两轮的不同字段。
  taskENTER_CRITICAL();
  available = (g_aht21_sample_valid != 0U);
  if (available != 0U)
  {
    *temperature_x10 = (int16_t)g_aht21_temperature_x10;
    *humidity_x10 = (uint16_t)g_aht21_humidity_x10;
  }
  taskEXIT_CRITICAL();

  return available;
}

static void sample_aht21(const bsp_soft_i2c_t *bus, aht21_sampler_t *sampler, uint32_t now_tick)
{
  uint32_t elapsed = now_tick - sampler->tick;
  bsp_aht21_result_t result;
  bsp_aht21_sample_t sample;

  switch (sampler->phase)
  {
    case AHT21_WARMING_UP:
      if (elapsed < AHT21_POWER_ON_TICKS)
      {
        return;
      }
      result = bsp_aht21_initialize(bus);
      if (result == BSP_AHT21_OK)
      {
        // 校准状态确认后保留一轮任务间隔，再发第一条测量命令。
        sampler->tick = osKernelGetTickCount() - AHT21_PERIOD_TICKS;
        sampler->phase = AHT21_IDLE;
        return;
      }
      sampler->phase = AHT21_OFFLINE;
      break;

    case AHT21_IDLE:
      if (elapsed < AHT21_PERIOD_TICKS)
      {
        return;
      }
      result = bsp_aht21_trigger(bus);
      sampler->tick = osKernelGetTickCount();
      if (result == BSP_AHT21_OK)
      {
        sampler->phase = AHT21_CONVERTING;
        return;
      }
      break;

    case AHT21_CONVERTING:
      // 芯片内部转换时总线已经释放，任务下一轮仍可读其它传感器。
      if (elapsed < AHT21_CONVERSION_TICKS)
      {
        return;
      }
      result = bsp_aht21_read_sample(bus, &sample);
      if ((result == BSP_AHT21_BUSY) && (elapsed < AHT21_TIMEOUT_TICKS))
      {
        return;
      }
      sampler->phase = AHT21_IDLE;
      if (result == BSP_AHT21_OK)
      {
        // 发布同一帧的温湿度，I²C 读写全部留在临界区外。
        taskENTER_CRITICAL();
        g_aht21_temperature_x10 = sample.temperature_x10;
        g_aht21_humidity_x10 = sample.humidity_x10;
        g_aht21_sample_count++;
        g_aht21_sample_valid = 1U;
        g_aht21_last_result = BSP_AHT21_OK;
        taskEXIT_CRITICAL();
        return;
      }
      break;

    case AHT21_OFFLINE:
    default:
      return;
  }

  taskENTER_CRITICAL();
  g_aht21_sample_valid = 0U;
  g_aht21_sample_errors++;
  g_aht21_last_result = result;
  taskEXIT_CRITICAL();
}

uint8_t app_sensor_get_pressure(uint32_t *pressure_pa)
{
  uint8_t available;

  if (pressure_pa == NULL)
  {
    return 0U;
  }

  // 有效位与数值要来自同一次发布。
  taskENTER_CRITICAL();
  available = (g_spl06_sample_valid != 0U);
  if (available != 0U)
  {
    *pressure_pa = g_spl06_pressure_pa;
  }
  taskEXIT_CRITICAL();

  return available;
}

static void sample_spl06(const bsp_soft_i2c_t *bus, spl06_sampler_t *sampler, uint32_t now_tick)
{
  uint32_t elapsed = now_tick - sampler->tick;
  bsp_spl06_result_t result;
  uint8_t chip_id = 0U;
  uint32_t pressure_pa;

  switch (sampler->phase)
  {
    case SPL06_STARTING:
      if (elapsed < SPL06_STARTUP_TICKS)
      {
        return;
      }
      result = bsp_spl06_initialize(bus, &s_spl06_calibration, &chip_id);
      g_spl06_chip_id = chip_id;
      if (result == BSP_SPL06_OK)
      {
        sampler->phase = SPL06_IDLE;
        sampler->tick = now_tick - SPL06_PERIOD_TICKS;
        return;
      }
      if ((result == BSP_SPL06_NOT_READY) && (elapsed < SPL06_TIMEOUT_TICKS))
      {
        return;
      }
      sampler->phase = SPL06_OFFLINE;
      break;

    case SPL06_IDLE:
      if (elapsed < SPL06_PERIOD_TICKS)
      {
        return;
      }
      result = bsp_spl06_start_temperature(bus);
      if (result == BSP_SPL06_OK)
      {
        sampler->phase = SPL06_WAIT_TEMPERATURE;
        sampler->tick = osKernelGetTickCount();
        return;
      }
      break;

    case SPL06_WAIT_TEMPERATURE:
      if (elapsed < SPL06_POLL_TICKS)
      {
        return;
      }
      result = bsp_spl06_start_pressure(bus);
      if (result == BSP_SPL06_OK)
      {
        sampler->phase = SPL06_WAIT_PRESSURE;
        sampler->tick = osKernelGetTickCount();
        return;
      }
      break;

    case SPL06_WAIT_PRESSURE:
      if (elapsed < SPL06_POLL_TICKS)
      {
        return;
      }
      result = bsp_spl06_read_pressure(bus, &s_spl06_calibration, &pressure_pa);
      if (result == BSP_SPL06_OK)
      {
        taskENTER_CRITICAL();
        g_spl06_pressure_pa = pressure_pa;
        g_spl06_sample_count++;
        g_spl06_sample_valid = 1U;
        g_spl06_last_result = BSP_SPL06_OK;
        taskEXIT_CRITICAL();
        sampler->phase = SPL06_IDLE;
        sampler->tick = now_tick;
        return;
      }
      break;

    case SPL06_OFFLINE:
    default:
      return;
  }

  // 转换期间每轮让出总线，超时或传输失败后隔一个采样周期重试。
  if ((result == BSP_SPL06_NOT_READY) && (elapsed < SPL06_TIMEOUT_TICKS))
  {
    return;
  }
  if (sampler->phase != SPL06_OFFLINE)
  {
    sampler->phase = SPL06_IDLE;
    sampler->tick = now_tick;
  }
  taskENTER_CRITICAL();
  g_spl06_sample_valid = 0U;
  g_spl06_sample_errors++;
  g_spl06_last_result = result;
  taskEXIT_CRITICAL();
}

static void notify_wrist_raise(osThreadId_t gui_thread)
{
  uint32_t flags = osThreadFlagsSet(gui_thread, APP_LVGL_WRIST_RAISED_FLAG);

  if ((flags & osFlagsError) != 0U)
  {
    g_wrist_notify_errors++;
  }
}

static uint8_t compass_is_level(const bsp_mpu6050_accel_t *accel)
{
  int32_t x = accel->x;
  int32_t y = accel->y;
  int32_t z = accel->z;

  // ±8 g 档下 1 g 约为 4096 计数。面朝上时 Z 为负，水平容差约 14 度。
  return (z >= -5000) && (z <= -3200) &&
         (((uint32_t)(x * x) + (uint32_t)(y * y)) <= (uint32_t)(z * z) / 16U);
}

static uint16_t clamp_u16(uint32_t value)
{
  return value > UINT16_MAX ? UINT16_MAX : (uint16_t)value;
}

static app_optical_sample_t s_optical;
static app_optical_diag_t s_optical_diag;
static uint16_t s_optical_stale_reads;
static volatile uint8_t s_optical_requested;
static uint8_t s_optical_running;
static uint8_t s_stop_pending;
static uint8_t s_retry_pending;
static uint32_t s_retry_tick;

void app_sensor_request_optical(uint8_t enabled)
{
  taskENTER_CRITICAL();
  s_optical_requested = enabled;
  taskEXIT_CRITICAL();
}

static void pause_optical(const bsp_soft_i2c_t *bus)
{
  app_optical_gate_reset();
  taskENTER_CRITICAL();
  s_optical.gate = APP_OPTICAL_GATE_WAIT_SAMPLE;
  s_optical.bpm = 0U;
  s_optical.raw = 0U;
  s_optical.motion = 0U;
  s_optical_diag.reason = 0U;
  s_optical_diag.points = 0U;
  s_optical_diag.ac_p2p = 0U;
  s_optical_diag.ac_rms_x10 = 0U;
  s_optical_diag.score_x1000 = 0U;
  s_optical_diag.cross_bpm = 0U;
  s_optical_diag.win_bpm = 0U;
  s_optical_diag.corr_bpm = 0U;
  s_optical_diag.out_bpm = 0U;
  s_optical_running = 0U;
  taskEXIT_CRITICAL();
  if (bsp_em7028_stop_sampling(bus))
  {
    s_stop_pending = 0U;
    s_retry_pending = 0U;
    g_em7028_sample_status = APP_EM7028_IDLE;
  }
  else
  {
    s_stop_pending = 1U;
    s_retry_pending = 1U;
    s_retry_tick = osKernelGetTickCount();
    g_em7028_sample_errors++;
    g_em7028_sample_status = APP_EM7028_CONFIG_ERROR;
  }
}

static uint8_t optical_active(const bsp_soft_i2c_t *bus)
{
  uint8_t requested;
  uint32_t now = osKernelGetTickCount();

  taskENTER_CRITICAL();
  requested = s_optical_requested;
  taskEXIT_CRITICAL();
  // 保留通过调试器触发的限时光学采集。
  if (g_em7028_capture_request || g_em7028_capture.status == EM7028_CAPTURE_RECORDING)
  {
    requested = 1U;
  }
  if (s_retry_pending && now - s_retry_tick < 1000U) return 0U;
  s_retry_pending = 0U;
  if (!requested)
  {
    if (s_optical_running || s_stop_pending) pause_optical(bus);
    return 0U;
  }
  if (s_optical_running) return 1U;
  if (!bsp_em7028_start_sampling(bus))
  {
    s_retry_pending = 1U;
    s_stop_pending = 1U;
    s_retry_tick = now;
    g_em7028_sample_status = APP_EM7028_CONFIG_ERROR;
    g_em7028_sample_errors++;
    return 0U;
  }
  s_stop_pending = 0U;
  taskENTER_CRITICAL();
  s_optical.tick = now;
  s_optical_running = 1U;
  taskEXIT_CRITICAL();
  g_em7028_sample_status = APP_EM7028_SAMPLING;
  // 首轮刚开转换，不消费上次测量的寄存器残值。
  return 0U;
}

void app_sensor_optical(app_optical_sample_t *sample)
{
  uint32_t now;
  uint8_t running;

  if (sample == NULL) return;
  taskENTER_CRITICAL();
  *sample = s_optical;
  running = s_optical_running;
  now = osKernelGetTickCount();
  if (running && now - sample->tick > 150U && s_optical_stale_reads < UINT16_MAX)
  {
    s_optical_stale_reads++;
  }
  taskEXIT_CRITICAL();
  if (now - sample->tick > 150U)
  {
    sample->gate = APP_OPTICAL_GATE_WAIT_SAMPLE;
    sample->bpm = 0U;
  }
}

void app_sensor_optical_diag(app_optical_diag_t *diag)
{
  if (diag == NULL) return;
  taskENTER_CRITICAL();
  *diag = s_optical_diag;
  diag->stale_reads = s_optical_stale_reads;
  taskEXIT_CRITICAL();
}

void app_sensor_run(osThreadId_t gui_thread)
{
  osThreadId_t thread = osThreadGetId();
  const bsp_soft_i2c_t *sensor_bus = bsp_sensor_bus_init();
  uint8_t optical_ready = 0U;
  uint8_t mpu_ready = 0U;
  uint16_t raw;
  bsp_mpu6050_accel_t accel;
  aht21_sampler_t aht21 = {AHT21_WARMING_UP, 0U};
  spl06_sampler_t spl06 = {SPL06_STARTING, 0U};
  uint32_t last_wrist_tick;
  uint32_t last_fifo_tick; // 上次批读或恢复的调度 tick。
  uint32_t now_tick;

  bsp_mpu6050_probe(sensor_bus);
  if (g_mpu6050_probe_status != BSP_MPU6050_ID_MATCH)
  {
    g_mpu6050_accel_status = MPU6050_ACCEL_PROBE_ERROR;
  }
  else
  {
    mpu_ready = bsp_mpu6050_start_accel(sensor_bus);
    g_mpu6050_accel_status = mpu_ready ? MPU6050_ACCEL_SAMPLING : MPU6050_ACCEL_CONFIG_ERROR;
    if (mpu_ready != 0U)
    {
      // 加速度初始化通过后才启用 FIFO，便于和直读通路对照。
      uint8_t fifo_ready = bsp_mpu6050_fifo_start(sensor_bus);

      taskENTER_CRITICAL();
      // 步数来源在初始化时选定，故障恢复不改用另一条时间线。
      s_fifo_steps_selected = fifo_ready;
      taskEXIT_CRITICAL();
      g_mpu6050_fifo_status = fifo_ready != 0U ? MPU6050_FIFO_RUNNING : MPU6050_FIFO_CONFIG_ERROR;
    }
  }

  bsp_em7028_probe(sensor_bus);
  if (g_em7028_probe_status != BSP_EM7028_ID_MATCH)
  {
    g_em7028_sample_status = APP_EM7028_PROBE_ERROR;
  }
  else
  {
    // 探测通过后先关闭转换，包括从旧固件软复位的情况。
    optical_ready = 1U;
    pause_optical(sensor_bus);
  }

  if (sensor_bus == NULL)
  {
    g_aht21_sample_errors++;
    g_aht21_last_result = BSP_AHT21_IO_ERROR;
    g_spl06_sample_errors++;
    g_spl06_last_result = BSP_SPL06_IO_ERROR;
    (void)app_magnetometer_step(sensor_bus, osKernelGetTickCount(), 0U);
    app_power_sensor_offline();
    osThreadExit();
    return;
  }

  last_wrist_tick = osKernelGetTickCount();
  aht21.tick = last_wrist_tick;
  spl06.tick = last_wrist_tick;
  last_fifo_tick = last_wrist_tick; // 先留一个采样窗口，再读取第一批。
  for (;;)
  {
    uint8_t optical_ok = 0U;
    uint8_t accel_ok = 0U;
    uint8_t magnetometer_online;

    // 快速采样与环境测量共用总线，环境测量按自己的周期推进。
    osDelay(OPTICAL_SAMPLE_DELAY_TICKS);
    if (app_power_sensor_parking())
    {
      // STOP 期间内核 tick 不走，先清除睡前光学周期及界面快照。
      if (s_optical_running || s_stop_pending) pause_optical(sensor_bus);
      app_power_sensor_checkpoint(service_stop_fifo, sensor_bus);
    }
    if (optical_ready && optical_active(sensor_bus))
    {
      optical_ok = bsp_em7028_read_raw(sensor_bus, &raw);

      if (optical_ok != 0U)
      {
        g_em7028_raw = raw;
        g_em7028_sample_count++;
      }
      else
      {
        g_em7028_sample_errors++;
      }
      // 采样结束后记录时间，失败时不给采集模块传旧读数。
      app_em7028_capture_step(osKernelGetTickCount(), optical_ok, optical_ok ? raw : 0U);
    }

    now_tick = osKernelGetTickCount();
    if (mpu_ready != 0U)
    {
      accel_ok = bsp_mpu6050_read_accel(sensor_bus, &accel);
      if (accel_ok != 0U)
      {
        g_mpu6050_accel_x = accel.x;
        g_mpu6050_accel_y = accel.y;
        g_mpu6050_accel_z = accel.z;
        g_mpu6050_sample_count++;
        // 直读用 RTOS 时钟，本机 1000 Hz 下一个 tick 对应 1 ms。
        app_pedometer_step(&s_direct_pedometer, accel.x, accel.y, accel.z, now_tick);
        taskENTER_CRITICAL();
        g_step_count = s_direct_pedometer.step_count;
        s_direct_steps_available = 1U;
        taskEXIT_CRITICAL();
        g_step_candidate_count = s_direct_pedometer.candidate_count;
        g_step_motion_counts = s_direct_pedometer.motion_counts;
        if ((app_sensor_fifo_wrist_available() == 0U) &&
            ((now_tick - last_wrist_tick) >= WRIST_SAMPLE_INTERVAL_MS))
        {
          last_wrist_tick = now_tick;
          if (app_wrist_step(accel.x, accel.y, accel.z) != 0U)
          {
            notify_wrist_raise(gui_thread);
          }
        }
      }
      else
      {
        g_mpu6050_sample_errors++;
      }
    }

    if (s_optical_running)
    {
      app_pulse_diag_t pulse_diag;
      // 门控只使用本轮直读数据，FIFO 批次有独立的采样时间线。
      app_optical_gate_step(now_tick, optical_ok ? &raw : NULL, accel_ok ? &accel : NULL);
      app_pulse_diag_get(&pulse_diag);
      taskENTER_CRITICAL();
      s_optical.tick = now_tick;
      s_optical.bpm = g_optical_bpm;
      s_optical.motion = g_optical_gate_motion_counts;
      s_optical.raw = optical_ok ? raw : 0U;
      s_optical.gate = (uint8_t)g_optical_gate_state;
      s_optical_diag.tick = pulse_diag.tick;
      s_optical_diag.seq = pulse_diag.seq;
      s_optical_diag.ac_p2p = pulse_diag.ac_p2p;
      s_optical_diag.ac_rms_x10 = pulse_diag.ac_rms_x10;
      s_optical_diag.score_x1000 = pulse_diag.score_x1000;
      s_optical_diag.reason = pulse_diag.reason;
      s_optical_diag.points = pulse_diag.points;
      s_optical_diag.cross_bpm = pulse_diag.cross_bpm;
      s_optical_diag.win_bpm = pulse_diag.win_bpm;
      s_optical_diag.corr_bpm = pulse_diag.corr_bpm;
      s_optical_diag.out_bpm = pulse_diag.out_bpm;
      s_optical_diag.opt_errors = clamp_u16(g_optical_gate_opt_errors);
      s_optical_diag.acc_errors = clamp_u16(g_optical_gate_acc_errors);
      s_optical_diag.gap_resets = clamp_u16(g_optical_gate_gap_resets);
      s_optical_diag.stale_reads = s_optical_stale_reads;
      taskEXIT_CRITICAL();
    }

    // 按无符号 tick 差限频，避免每一轮传感器循环都访问 FIFO。
    if (((g_mpu6050_fifo_status == MPU6050_FIFO_RUNNING) ||
         (g_mpu6050_fifo_status == MPU6050_FIFO_RECOVERY_PENDING)) &&
        ((now_tick - last_fifo_tick) >= MPU6050_FIFO_POLL_TICKS))
    {
      uint32_t baseline = app_wrist_raise_count();

      last_fifo_tick = now_tick;
      (void)update_mpu6050_fifo(sensor_bus, 1U);
      if (app_wrist_raise_count() != baseline)
      {
        notify_wrist_raise(gui_thread);
      }
    }

    sample_aht21(sensor_bus, &aht21, osKernelGetTickCount());
    sample_spl06(sensor_bus, &spl06, osKernelGetTickCount());
    magnetometer_online = app_magnetometer_step(sensor_bus, osKernelGetTickCount(),
                                                (accel_ok != 0U) && compass_is_level(&accel));
    if ((mpu_ready == 0U) && (optical_ready == 0U) && (magnetometer_online == 0U) &&
        (aht21.phase == AHT21_OFFLINE) && (spl06.phase == SPL06_OFFLINE))
    {
      app_power_sensor_offline();
      osThreadExit();
      return;
    }
    g_em7028_stack_min_bytes = osThreadGetStackSpace(thread);
  }
}
