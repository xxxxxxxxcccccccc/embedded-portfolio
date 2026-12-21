# WebSocket 下发协议解析库

## 协议格式

前端通过 WebSocket 下发纯字符串，单片机收到后直接按字符串解析，不使用 JSON。

当前支持的命令：

```text
MAX30102_ON
MAX30102_OFF
SPO2_MEASURE
MPU6050_ON
MPU6050_OFF
```

解析函数会自动忽略字符串前后的空格、`\r`、`\n`、`\t`。

血氧测量流程：

```text
网页点击测量血氧 -> 下发 SPO2_MEASURE
STM32 立即返回：SPO2_STATUS=MEASURING
测量结束返回：SPO2=98,HR=75,FINGER=1,VALID=1,STATE=2,LOW=90,HIGH=100,ALARM=0
```

语音模块也复用同一套血氧测量流程：

```text
ASR-Pro 通过 USART1 发送 measure
STM32 通过 USART3/M100P 向网站返回：SPO2_STATUS=MEASURING
测量结束后继续通过 USART3/M100P 向网站返回：SPO2=98,HR=75,FINGER=1,VALID=1,STATE=2,LOW=90,HIGH=100,ALARM=0
STM32 同时通过 USART1 向 ASR-Pro 返回：over
```

串口分配：

```text
USART1：ASR-Pro，115200 8N1，PA9=TX，PA10=RX
USART3：M100P/WebSocket，115200 8N1，PB10=TX，PB11=RX
```

字段说明：

```text
SPO2   血氧估算值，单位 %
HR     心率估算值，单位 BPM；0 表示本次未估算出心率
FINGER 1 表示检测到手指，0 表示未检测到
VALID  1 表示本次结果有效，0 表示失败或无手指
STATE  MAX30102_MEASURE_* 状态枚举值
LOW    血氧过低阈值，单位 %
HIGH   血氧过高阈值，单位 %
ALARM  1 表示血氧低于 LOW 或高于 HIGH，0 表示未触发
```

注意：MAX30102 当前算法用于课设演示和趋势观察，不作为医疗诊断依据。

MPU6050 实时显示流程：

```text
网页开启姿态模块 -> 下发 MPU6050_ON
STM32 立即返回：MPU6050_STATUS=ON
STM32 每 200ms 返回一次：
MPU6050=1,VALID=1,FALL=0,AX=12,AY=-5,AZ=998,GX=0,GY=1,GZ=0,ROLL=3,PITCH=-7,YAW=0,TEMP=295,ST=0

网页关闭姿态模块 -> 下发 MPU6050_OFF
STM32 立即返回：MPU6050_STATUS=OFF
```

字段说明：

```text
VALID 1 表示本次 MPU6050 数据有效，0 表示无效
FALL  1 表示触发跌倒检测，0 表示未触发
AX/AY/AZ 加速度，单位 mg
GX/GY/GZ 角速度，单位 dps
ROLL/PITCH/YAW 姿态角，放大 10 倍发送，网页显示时除以 10
TEMP 温度，放大 10 倍发送，网页显示时除以 10
ST mpu6050_status_t 状态值
```

注意：MPU6050 没有磁力计，YAW 是由 Z 轴陀螺仪积分得到的相对角。固件启动时会校准 Z 轴零偏，但它仍然不是绝对航向角。

DHT11 温湿度自动上报：

```text
STM32 每 2000ms 返回一次：
DHT11=1,VALID=1,TEMP=295,HUM=530,ST=0
```

字段说明：

```text
VALID 1 表示本次温湿度数据有效，0 表示无效
TEMP 温度，放大 10 倍发送，网页显示时除以 10
HUM 湿度，放大 10 倍发送，网页显示时除以 10
ST dht11_status_t 状态值
```

MQ2 气体自动上报：

```text
STM32 每 1000ms 返回一次：
MQ2=1,VALID=1,RAW=2179,MV=1755,DO=0,CONC=53,TH=65,ALARM=0
```

字段说明：

```text
VALID 1 表示本次 MQ2 数据有效，0 表示无效
RAW ADC 原始值
MV  MQ2 AO 电压，单位 mV
DO  MQ2 模块数字输出电平，0 表示低电平，1 表示高电平
CONC MQ2 浓度指数，单位 %；未标定前由 ADC 原始值换算，不等同 ppm
TH  MQ2 报警阈值，单位 %
ALARM 1 表示 CONC 大于等于 TH，0 表示未触发
```

网页端会按行解析 WebSocket 收到的数据；如果 M100P 一次转发多行传感器数据，MQ2、DHT11、GPS、血氧等会被拆开分别刷新。


GPS 位置自动上报：

```text
STM32 每 1000ms 返回一次：
GPS=1,VALID=1,FIX=1,SAT=6,LAT=229823870,LON=1163191258,AGE=900
```

字段说明：

```text
VALID 1 表示 GPS 语句已被解析，0 表示还没有收到有效语句
FIX   1 表示已定位，0 表示未定位
SAT   卫星数
LAT   纬度，放大 10000000 倍发送
LON   经度，放大 10000000 倍发送
AGE   距离上次 GPS 数据更新的时间，单位 ms
```

网页端只有在 `FIX=1` 时更新高德地图位置和轨迹；`FIX=0` 时只显示未定位，不绘制旧坐标。
## 文件位置

```text
Components/ws_protocol/ws_protocol.c
Components/ws_protocol/ws_protocol.h
APP/ws_protocol_app.c
APP/ws_protocol_app.h
```

`Components/ws_protocol` 是低耦合协议库，不依赖 HAL，也不直接控制具体硬件。

`APP/ws_protocol_app` 是应用示例，演示如何把协议命令绑定到具体硬件控制函数。

## 核心用法

初始化：

```c
static ws_protocol_t protocol;

ws_protocol_init(&protocol);
ws_protocol_set_callback(&protocol, my_command_callback, my_context);
```

收到 WebSocket 数据后解析：

```c
ws_protocol_parse(&protocol, rx_buffer, rx_length);
```

回调示例：

```c
static void my_command_callback(ws_protocol_command_t command, void *user_context)
{
  switch (command)
  {
    case WS_PROTOCOL_COMMAND_MAX30102_ON:
      max30102_app_set_enable(1);
      break;

    case WS_PROTOCOL_COMMAND_MAX30102_OFF:
      max30102_app_set_enable(0);
      break;

    case WS_PROTOCOL_COMMAND_SPO2_MEASURE:
      max30102_app_start_measure();
      break;

    case WS_PROTOCOL_COMMAND_MPU6050_ON:
      mpu6050_app_set_enable(1);
      break;

    case WS_PROTOCOL_COMMAND_MPU6050_OFF:
      mpu6050_app_set_enable(0);
      break;

    default:
      break;
  }
}
```

## 接入到现有接收框架

如果你的 WebSocket 下发数据已经保存到一个 buffer 中，可以直接调用：

```c
ws_protocol_app_parse_buffer(buffer, length);
```

如果不想使用示例 APP 层，也可以直接使用底层库：

```c
ws_protocol_parse(&protocol, buffer, length);
```

