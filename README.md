# Embedded Portfolio · 嵌入式固件项目集

> 作者：薛晨｜广东工业大学 机械电子工程（2028 届本科）  
> 方向：MCU / STM32 / FreeRTOS / 嵌入式软件开发

本仓库集中整理了三个已完成实板验证的代表性嵌入式项目源码（仅收录核心应用层、板级驱动与通用组件，省略体量较大的厂商 HAL / LVGL 第三方库与编译产物，以便快速审阅代码结构与工程思路）。

## 项目总览

| 目录 | 主控平台 | 系统/调度 | 核心技术栈与亮点 | 状态与边界 |
|---|---|---|---|---|
| [01-stm32f411-rtos-watch](01-stm32f411-rtos-watch/README.md) | STM32F411CEU6<br>(100 MHz) | FreeRTOS + CMSIS-RTOS2 + LVGL 8.2 | `USART1` 循环 DMA + `IDLE/HT/TC` + 512 B `RingBuffer`、28 行 SPI1 双缓冲 DMA、`ebtn` 回调按键、`STOP` 低功耗 + RTC 批读 MPU6050 FIFO、48 KB Bootloader + YMODEM/CRC32 | 基于 OV-Watch 开源硬件二次开发；实板已验证串口、按键、双缓冲、STOP 计步与复位重传；无血氧、无双分区回滚、待机电流待测 |
| [02-stm32f103-smart-helmet](02-stm32f103-smart-helmet/README.md) | STM32F103C8T6<br>(72 MHz) | 裸机合作式时间片调度（10 路任务） | 函数指针任务表 + 无符号 `HAL_GetTick()` 差值调度、`USART2/3` `DMA_NORMAL + ReceiveToIdle` + 128 B `RingBuffer`、GPS NMEA `RMC/GGA` 跨批解析、M100P WebSocket 字符串协议回调、语音限频防抖 | 课程设计原型；含阻塞式串口发送，非硬实时，未执行 NMEA XOR 校验 |
| [03-ch32v203-balance-car](03-ch32v203-balance-car/README.md) | CH32V203C8T6<br>(RISC-V) | TIM4 1 ms 时基 / 10 ms 周期控制环 | `TIM2/TIM3` 硬件正交编码器（`TI12`）测速、MG513 PWM 驱动、MPU6050 直立 PD + 速度 PI（低通滤波 + 积分限幅）+ 转向环、60° 倾倒断输出与无反馈故障保护 | 个人实践项目；保留实测映射校准与故障保护逻辑 |

## 工程说明与事实边界

- **代码分层**：三个项目均按 **核心生成层（Core）/ 应用业务层（App）/ 板级驱动层（BSP/Driver）/ 纯 C 通用组件（Components）** 分层，避免把业务堆叠在 `main.c` 或 `freertos.c`。
- **协作说明**：部分模块（如手表 Bootloader、低功耗停靠与光学估算试验）在开发过程中借助 AI 工具辅助生成样板代码和排查思路，个人主要负责工程配置、核心串口/按键联调、架构检查与实板验证。
- **未包含内容**：个人实测原始 CSV 波形、开发过程日志、构建输出、第三方厂商 SDK（ST HAL / WCH 外设库 / LVGL）及本地网页服务端测试日志均不纳入本仓库。
- **开源致谢**：手表项目硬件设计与部分 BSP 遵循 `OV-Watch` 开源许可（详见 [LICENSE-OV-Watch.txt](01-stm32f411-rtos-watch/watch_f411/BSP/LICENSE-OV-Watch.txt)）；环形缓冲区遵循 [LICENSE](01-stm32f411-rtos-watch/watch_f411/Components/ringbuffer/LICENSE)。
