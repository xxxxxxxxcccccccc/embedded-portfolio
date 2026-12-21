#ifndef WATCH_BSP_POWER_H
#define WATCH_BSP_POWER_H

#include <stdint.h>

typedef struct
{
  uint16_t adc_counts;
  uint16_t millivolts;
} bsp_power_battery_sample_t;

typedef enum
{
  BSP_POWER_STOP_SKIPPED,
  BSP_POWER_STOP_KEY2_BEFORE_SLEEP,
  BSP_POWER_STOP_WAKE_KEY2,
  BSP_POWER_STOP_WAKE_OTHER,
  BSP_POWER_STOP_WAKE_RTC
} bsp_power_stop_result_t;

// 从已停妥外设的任务调用，调用者负责暂停 RTOS 调度。
bsp_power_stop_result_t bsp_power_stop_once(uint32_t starting_edges);

// 电池任务调用，转换与停止均成功后才提交样本。
uint8_t bsp_power_read_battery(bsp_power_battery_sample_t *sample);

// 释放电源保持后，单独电池供电的系统可能立即掉电。
void bsp_power_release_hold(void);

#endif
