# CH32V203C8T6 两轮自平衡小车（编码器 + 串级 PID）

基于 **WCH CH32V203C8T6**（RISC-V）的两轮自平衡小车固件，采用 **`App / Driver / User / Uart`** 分层，使用 **TIM4** 提供 1 ms 时基搭建 10 ms 周期控制环，驱动 **MG513** 直流减速电机。

> 本目录仅收录自写应用与驱动源码，不含 `obj/` 构建产物与 WCH 厂商外设库。

## 核心设计

1. **硬件正交编码器测速与方向校准（`Driver/encoder_driver.c`）**
   - `TIM2`（PA0/PA1）与 `TIM3`（PA6/PA7）配置为 **`TIM_EncoderMode_TI12`** 正交解码模式；联调中按实板开环输出反馈校准了左右电机通道与编码器逻辑映射。
2. **串级 PID 平衡控制与保护（`App/balance_app.c` & `App/speed_pid_app.c`）**
   - **直立环（PD）**：结合 MPU6050 倾角与角速度输出平衡力矩（默认 `Kp = -69.0`, `Kd = -0.6`，输出限幅 `±500`）。
   - **速度环（PI）**：速度低通滤波（`α = 0.30`）+ **积分限幅（`±20000`）** 抑制积分饱和导致的松手/落地猛冲超调。
   - **安全保护**：倾角超过 **60°**（`BALANCE_FALL_LIMIT_CENTI = 6000`）切断输出；速度环监测编码器无反馈异常故障状态（`SPEED_PID_FAULT_NO_ENCODER_FEEDBACK`）。
3. **10 ms 周期调度（`App/scheduler.c`）**
   - 以 `TIM4` 1 ms 中断作为 tick 源，主循环按无符号时间差以 10 ms 周期依次调用 `SpeedPid_App_Task`、`Mpu6050_App_Task`、`Balance_App_Task` 与 `Uart_App_Task`。

## 调试积累

- 在早期多任务调试版本中曾因任务栈过小配合串口格式化打印引发栈溢出，后续养成关注栈水位与控制输出限幅的工程习惯。
