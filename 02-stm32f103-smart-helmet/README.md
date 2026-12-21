# STM32F103C8T6 智能安全头盔（裸机调度 + 多串口 DMA + M100P）

面向多传感器状态监测与远程状态上报的课程设计原型，主控 **STM32F103C8T6**（72 MHz），采用 **`Core / APP / Components / Doc`** 分层。

> 本目录仅收录嵌入式固件核心代码与协议文档，不含 HAL 厂商库及本地测试服务日志。

## 核心亮点

1. **非阻塞合作式时间片轮询调度器（`APP/scheduler.c`）**
   - 在无 RTOS 的 F103 上，使用 **函数指针任务表 + 无符号 `HAL_GetTick()` 差值** 管理 10 路周期任务（`Uart_Relay_Task` 10 ms、`mpu6050` 20 ms、`max30102` 40 ms、`voice` 50 ms、`gps` 200 ms、`dht11` 2000 ms 等），天然避免 32 位 tick 回绕问题。
2. **多串口 DMA 接收封装（`Components/uart_driver/`）**
   - `USART2`（GPS）和 `USART3`（M100P WebSocket 联网）复用 `uart_driver`：采用 **`DMA_NORMAL + ReceiveToIdle`**，回调内停 DMA、按本次长度写入 **128 B `RingBuffer`** 后重启接收。
   - *与手表项目的对比*：本早期方案实现简洁，但回调内包含停 DMA 与清零窗口，连续高速流下抗丢字节能力不如手表的 `DMA_CIRCULAR + NDTR + HT/TC` 方案。
3. **GPS NMEA 跨批行解析（`APP/gps_app.c`）**
   - 每轮从环缓读取最多 64 B，跨批拼接至换行符后解析 `RMC / GGA` 报文，提取定位有效位、卫星数并将度分格式转换为十进制度数 × 10⁷ 定点整数。
4. **M100P WebSocket 轻量指令协议与回调（`APP/ws_protocol_app.c` & `Doc/ws_protocol.md`）**
   - 针对 F103 资源约束采用纯字符串键值协议（不引入 JSON 库），解析组件通过函数指针结构体解耦业务控制命令。
5. **语音告警防抖与冷却（`APP/voice_app.c`）**
   - 区分三种时间保护：相邻播报最短间隔 **1 s**、同一告警词 **2 s** 内不重复发送、持续告警进入 **15 s** 冷却。

## 当前边界

- 串口发送函数使用阻塞式 `HAL_UART_Transmit`，因此不宣称「全系统绝对无阻塞」或硬实时保证。
- `gps_app.c` 会截去 `*` 校验后缀，尚未执行 NMEA XOR 校验和检查。
- MAX30102 算法仅用于课设趋势演示，不构成医疗诊断依据。
