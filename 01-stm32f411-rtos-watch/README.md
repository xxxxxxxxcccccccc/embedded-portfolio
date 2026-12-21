# STM32F411 智能手表固件（FreeRTOS + LVGL 8.2）

基于 **OV-Watch** 开源硬件进行二次开发的多传感器手表固件，使用 **STM32CubeMX + Keil MDK（AC5 V5.06）** 构建，系统时钟配置为 **HSI + PLL 100 MHz**（片内 512 KB Flash / 128 KB SRAM）。

> 本目录仅展示核心应用、板级驱动、Bootloader 业务代码与共享 UI 源码（不含 ST HAL、FreeRTOS、LVGL 库及个人原始 CSV 数据）。

## 系统架构

```mermaid
flowchart TD
    subgraph Tasks["FreeRTOS 三任务架构"]
        GUI["guiTask (Normal, 4096 B)<br/>LVGL / 触摸 / ebtn 按键 / 蓝牙协议"]
        OPT["opticalTask (BelowNormal1, 1024 B)<br/>独占 PB13/PB14 软件 I²C"]
        HB["heartbeatTask (BelowNormal, 1024 B)<br/>ADC 电池 / 心跳 / 栈监控"]
    end

    UART_DMA["USART1 循环 DMA (128 B)<br/>HT / TC / IDLE 中断 (优先级 5)"] --> RB["512 B RingBuffer"]
    RB -->|"短临界区拷贝 ≤64 B"| GUI
    GUI -->|"28 行双缓冲 (26.88 KB)<br/>osThreadFlags 异步等待"| LCD["50 MHz SPI1 LCD"]
    OPT --> SENS["MPU6050 / EM7028 / AHT21 / SPL06 / LSM303"]
    OPT -->|"只读快照"| GUI
    GUI <-->|"事件标志组停靠"| PWR["STOP 低功耗 + RTC 1s 唤醒读 FIFO"]
```

## 核心目录说明

| 路径 | 职责 |
|---|---|
| `watch_f411/Core/Src/freertos.c` | 任务创建与薄循环入口（业务不堆进 `freertos.c`） |
| `watch_f411/App/uart_app.c` | USART1 128 B 循环 DMA + `HT/TC/IDLE` + `NDTR` 双段回绕搬运至 512 B `RingBuffer` |
| `watch_f411/App/app_time_sync.c` | 跨 DMA 批处理文本行解析（1500 ms 无符号超时、`s_discard` 丢弃锁）、`opt?` / `optd?` / `stats?` 查询 |
| `watch_f411/App/ebtn_app.c` | `ebtn` 状态机回调接入、KEY1 长按关机与 KEY2 短按息屏/亮屏 |
| `watch_f411/App/app_lvgl.c` | 28 行双缓冲 RGB565（`LV_COLOR_16_SWAP == 1`）+ SPI1 DMA + `osThreadFlagsWait/Set` |
| `watch_f411/App/app_sensor.c` | 单任务独占软件 I²C，顺序采样五路传感器并执行运动门控/计步/抬腕逻辑 |
| `watch_f411/App/app_power.c` & `BSP/bsp_power.c` | 多任务停靠进 `STOP`、关停 `SysTick/TIM2`、醒后恢复 100 MHz PLL、电池 ADC 分压换算 |
| `watch_bootloader/App/boot_app.c` | 48 KB Bootloader（`0x08000000`）校验偏移 APP（`0x0800C000`）向量表、关中断、切 `SCB->VTOR` 跳转 |
| `shared_ui/` | 与 Ubuntu SDL2 模拟器复用的 LVGL 页面源码 |

## 实板验证证据与关键数值

- **按键消抖与硬件排障**：排查出 PA4（KEY2）硬件外部下拉与误开的内部上拉冲突，改为 `GPIO_NOPULL` 后恢复；实测单次短按触发 **2～4 次原始上升沿中断**，经 `ebtn` 消抖稳定输出 **1 次短按事件**。
- **栈水位与资源（`stats?` 实测）**：`guiTask` / `opticalTask` / `heartbeatTask` 最小剩余栈分别为 **2392 B / 476 B / 860 B**（分配 4096 / 1024 / 1024 B）；`stats?` 同步输出 FreeRTOS 堆余量及 LVGL 池 `free_size` / `free_biggest_size` 观察碎片。
- **低功耗与 FIFO 计步**：定位并修复「手动 STOP 黑屏后仍打印心跳」（取消码定位到串口 RX 故障阻止休眠）；恢复接收流程后，实板确认息屏期间由 RTC 每秒唤醒批量读取 MPU6050 FIFO，行走亮屏后步数正常更新及抬腕亮屏。
- **Bootloader 升级恢复**：通过蓝牙 SPP / YMODEM 实板验证传输中复位 MCU 后留在恢复模式，从头重传 **412,016 B** 镜像经 CRC32 校验通过后正常启动表盘。

## 当前边界（不夸大）

- **光学心率**：仅做 EM7028 静止心率估算试验（装壳无遮光泡棉下仍间歇出数，准确度未经参考设备标定）；**未实现血氧功能**。
- **升级机制**：受片内 512 KB Flash 容量限制（APP 约 388 KB），**无 A/B 双分区自动回滚，无断点续传**；全断电恢复尚未独立验证；CRC32 仅用于完整性检错，不等同于防篡改安全签名。
- **待测项**：整机 STOP 待机电流、唤醒延迟及长期运行稳定性尚未完成仪器级定量测量。

## 许可

- 硬件参考与部分 BSP 遵循 `watch_f411/BSP/LICENSE-OV-Watch.txt`；`ringbuffer` 遵循 `watch_f411/Components/ringbuffer/LICENSE`。
