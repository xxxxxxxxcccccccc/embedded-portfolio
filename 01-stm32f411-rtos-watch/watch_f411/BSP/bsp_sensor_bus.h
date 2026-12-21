/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_SENSOR_BUS_H
#define WATCH_BSP_SENSOR_BUS_H

#include "bsp_soft_i2c.h"

// 由传感器任务在启动时调用，失败时返回 NULL。总线在该任务内独占访问。
const bsp_soft_i2c_t *bsp_sensor_bus_init(void);

#endif
