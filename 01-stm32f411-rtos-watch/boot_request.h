#ifndef WATCH_BOOT_REQUEST_H
#define WATCH_BOOT_REQUEST_H

// APP 与 Bootloader 共用 RTC 备份寄存器 DR2，DR1 仍由日历独占。
#define WATCH_BOOT_REQUEST_MAGIC 0x42545550UL

#endif
