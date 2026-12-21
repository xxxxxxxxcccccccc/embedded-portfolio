/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BSP_WDOG_H
#define WATCH_BSP_WDOG_H

#include <stdint.h>

// GPIO 初始化完成后，由 GUI 独占看门狗控制信号。
void bsp_wdog_connect(void);
void bsp_wdog_toggle_wdi(void);
void bsp_wdog_bypass(void);
// 启动时取走本次复位标志，避免下次启动混入旧标志。
uint32_t bsp_wdog_take_reset_flags(void);

#endif
