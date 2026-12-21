/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef WATCH_BOOT_APP_H
#define WATCH_BOOT_APP_H

#include <stdint.h>

uint8_t boot_app_vectors_valid(uint32_t image_bytes);

// 上电或升级成功后由主线程调用，KEY1 按住或校验失败时返回恢复模式。
void boot_app_try_start(void);

#endif
