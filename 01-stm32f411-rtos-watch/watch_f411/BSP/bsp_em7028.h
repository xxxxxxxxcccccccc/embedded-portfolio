/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_EM7028_H
#define WATCH_BSP_EM7028_H

#include <stdint.h>
#include "bsp_soft_i2c.h"

typedef enum
{
  BSP_EM7028_NOT_RUN,
  BSP_EM7028_ID_MATCH,
  BSP_EM7028_BUS_ERROR,
  BSP_EM7028_ID_MISMATCH,
  BSP_EM7028_TIMEBASE_ERROR
} bsp_em7028_status_t;

extern volatile uint32_t g_em7028_probe_status;
extern volatile uint32_t g_em7028_id;

// 由拥有总线的传感器任务调用，各接口使用同一个 bus。
void bsp_em7028_probe(const bsp_soft_i2c_t *bus);
uint8_t bsp_em7028_start_sampling(const bsp_soft_i2c_t *bus);
// 关闭光学转换，失败时由传感器任务决定重试。
uint8_t bsp_em7028_stop_sampling(const bsp_soft_i2c_t *bus);
// 返回 1 时 raw 有效。通信失败或高字节变化时保留原值。
uint8_t bsp_em7028_read_raw(const bsp_soft_i2c_t *bus, uint16_t *raw);

#endif
