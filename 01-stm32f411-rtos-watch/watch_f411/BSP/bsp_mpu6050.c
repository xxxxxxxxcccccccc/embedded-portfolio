/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_mpu6050.h"
#include <stddef.h>

#define MPU6050_I2C_ADDRESS 0x68U
#define MPU6050_WHO_AM_I_REGISTER 0x75U
#define MPU6050_EXPECTED_ID 0x68U
#define MPU6050_SAMPLE_DIV_REGISTER 0x19U // 调节寄存器输出和 FIFO 写入的采样频率。
#define MPU6050_CONFIG_REGISTER 0x1AU // 选择数字低通滤波档位。
#define MPU6050_ACCEL_CONFIG_REGISTER 0x1CU
#define MPU6050_FIFO_EN_REGISTER 0x23U // 选择写入 FIFO 的数据源。
#define MPU6050_INT_STATUS_REGISTER 0x3AU // 读取时清除已锁存的中断状态，批读用溢出位。
#define MPU6050_USER_CTRL_REGISTER 0x6AU // 控制 FIFO 总开关和复位。
#define MPU6050_FIFO_COUNT_HIGH_REGISTER 0x72U // 连读两个字节时先读高字节，锁存同一时刻的计数。
#define MPU6050_FIFO_DATA_REGISTER 0x74U // 每读一个字节就弹出队头的最旧字节。
#define MPU6050_ACCEL_X_HIGH_REGISTER 0x3BU
#define MPU6050_PWR_MGMT_1_REGISTER 0x6BU
#define MPU6050_PWR_MGMT_2_REGISTER 0x6CU
#define MPU6050_AWAKE_INTERNAL_CLOCK 0x00U
#define MPU6050_GYRO_AXES_STANDBY 0x07U
#define MPU6050_ACCEL_RANGE_8G (2U << 3)
#define MPU6050_DLPF_21_HZ 4U // 加速度低通带宽 21 Hz，分频基准为 1 kHz。
// 分频基准为 1 kHz，每毫秒一拍，分频寄存器写入拍数减一。
#define MPU6050_FIFO_SAMPLE_DIVIDER (BSP_MPU6050_FIFO_SAMPLE_PERIOD_MS - 1U)
#define MPU6050_FIFO_ACCEL_ONLY 0x08U // 只写入 X、Y、Z 加速度，避免帧长混入其他通道。
#define MPU6050_FIFO_RESET 0x04U // 仅在 FIFO 总开关关闭时有效。
#define MPU6050_FIFO_ENABLE 0x40U // 打开 FIFO 总开关，允许芯片写入、主机读取。
#define MPU6050_FIFO_OVERFLOW_FLAG 0x10U // 置位表示 FIFO 已溢出，旧数据可能已被覆盖。
#define MPU6050_FIFO_CAPACITY_BYTES 1024U // 芯片 FIFO 总容量，单位为字节。
#define MPU6050_ACCEL_FRAME_BYTES 6U // 三轴各占两个字节，高字节在前。

volatile uint32_t g_mpu6050_probe_status;
volatile uint32_t g_mpu6050_id;

static int16_t decode_accel_axis(const uint8_t *bytes)
{
  int32_t value = ((uint16_t)bytes[0] << 8) | bytes[1];

  // 将芯片的 16 位补码转成有符号值，缩窄前先保证数值在 int16_t 范围内。
  if (value >= 32768)
  {
    value -= 65536;
  }
  return (int16_t)value;
}

// 数据寄存器和 FIFO 的三轴字节顺序相同，两条路径共用解码。
static void decode_accel_frame(const uint8_t *bytes, bsp_mpu6050_accel_t *sample)
{
  sample->x = decode_accel_axis(&bytes[0]);
  sample->y = decode_accel_axis(&bytes[2]);
  sample->z = decode_accel_axis(&bytes[4]);
}

void bsp_mpu6050_probe(const bsp_soft_i2c_t *bus)
{
  uint8_t id;

  g_mpu6050_probe_status = BSP_MPU6050_NOT_RUN;
  g_mpu6050_id = 0U;

  if (bus == NULL)
  {
    g_mpu6050_probe_status = BSP_MPU6050_TIMEBASE_ERROR;
    return;
  }
  if (bsp_soft_i2c_read_registers(bus, MPU6050_I2C_ADDRESS,
                                 MPU6050_WHO_AM_I_REGISTER, &id, 1U) == 0U)
  {
    g_mpu6050_probe_status = BSP_MPU6050_BUS_ERROR;
    return;
  }

  g_mpu6050_id = id;
  g_mpu6050_probe_status = (id == MPU6050_EXPECTED_ID) ? BSP_MPU6050_ID_MATCH : BSP_MPU6050_ID_MISMATCH;
}

uint8_t bsp_mpu6050_start_accel(const bsp_soft_i2c_t *bus)
{
  if ((bus == NULL) || (g_mpu6050_probe_status != BSP_MPU6050_ID_MATCH))
  {
    return 0U;
  }

  return bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS,
                                    MPU6050_PWR_MGMT_1_REGISTER, MPU6050_AWAKE_INTERNAL_CLOCK) &&
         bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS,
                                    MPU6050_PWR_MGMT_2_REGISTER, MPU6050_GYRO_AXES_STANDBY) &&
         bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS,
                                    MPU6050_ACCEL_CONFIG_REGISTER, MPU6050_ACCEL_RANGE_8G);
}

uint8_t bsp_mpu6050_read_accel(const bsp_soft_i2c_t *bus, bsp_mpu6050_accel_t *sample)
{
  uint8_t bytes[MPU6050_ACCEL_FRAME_BYTES];

  // 连读同一组寄存器，避免分别读取三轴时混入两次转换的数据。
  if ((bus == NULL) || (sample == NULL) ||
      (bsp_soft_i2c_read_registers(bus, MPU6050_I2C_ADDRESS,
                                  MPU6050_ACCEL_X_HIGH_REGISTER, bytes, sizeof bytes) == 0U))
  {
    return 0U;
  }

  decode_accel_frame(bytes, sample);
  return 1U;
}

// 传感器任务独占总线，复位期间没有其他代码读写 FIFO。
uint8_t bsp_mpu6050_fifo_restart(const bsp_soft_i2c_t *bus)
{
  uint8_t status;

  if (bus == NULL)
  {
    return 0U;
  }

  // 先关闭 FIFO 才能复位。重新启用前读中断状态，清掉旧的溢出标志。
  return bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS, MPU6050_USER_CTRL_REGISTER, 0U) &&
         bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS, MPU6050_USER_CTRL_REGISTER, MPU6050_FIFO_RESET) &&
         bsp_soft_i2c_read_registers(bus, MPU6050_I2C_ADDRESS, MPU6050_INT_STATUS_REGISTER, &status, 1U) &&
         bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS, MPU6050_USER_CTRL_REGISTER, MPU6050_FIFO_ENABLE);
}

// 在加速度计已工作的前提下配置 FIFO，复位后再开始积累新样本。
uint8_t bsp_mpu6050_fifo_start(const bsp_soft_i2c_t *bus)
{
  if (bus == NULL)
  {
    return 0U;
  }

  // 打开低通滤波后，以 1 kHz 为基准分频，1000 / (19 + 1) = 50 Hz。
  return bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS, MPU6050_CONFIG_REGISTER, MPU6050_DLPF_21_HZ) &&
         bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS, MPU6050_SAMPLE_DIV_REGISTER, MPU6050_FIFO_SAMPLE_DIVIDER) &&
         bsp_soft_i2c_write_register(bus, MPU6050_I2C_ADDRESS, MPU6050_FIFO_EN_REGISTER, MPU6050_FIFO_ACCEL_ONLY) &&
         bsp_mpu6050_fifo_restart(bus);
}

// 先检查字节数和溢出，再读完整帧。成功后才提交整个批次。
bsp_mpu6050_fifo_result_t bsp_mpu6050_fifo_read(const bsp_soft_i2c_t *bus,
                                                 bsp_mpu6050_fifo_batch_t *batch)
{
  uint8_t count_bytes[2]; // FIFO 字节计数，高字节在前。
  uint8_t bytes[BSP_MPU6050_FIFO_MAX_BATCH_FRAMES * MPU6050_ACCEL_FRAME_BYTES]; // 暂存原始字节，校验通过再解码。
  uint8_t status;
  uint16_t bytes_available;
  uint16_t frames_available;
  uint16_t index;

  // 总线无效或计数、状态读取失败时，调用方没有可靠依据继续读队列。
  if ((bus == NULL) || (batch == NULL) ||
      (bsp_soft_i2c_read_registers(bus, MPU6050_I2C_ADDRESS, MPU6050_FIFO_COUNT_HIGH_REGISTER,
                                   count_bytes, sizeof count_bytes) == 0U) ||
      (bsp_soft_i2c_read_registers(bus, MPU6050_I2C_ADDRESS, MPU6050_INT_STATUS_REGISTER,
                                   &status, 1U) == 0U))
  {
    return BSP_MPU6050_FIFO_IO_ERROR;
  }

  // 满容量也按溢出处理，此时帧边界可能已经失效。
  bytes_available = (uint16_t)(((uint16_t)count_bytes[0] << 8) | count_bytes[1]);
  if (((status & MPU6050_FIFO_OVERFLOW_FLAG) != 0U) || (bytes_available >= MPU6050_FIFO_CAPACITY_BYTES))
  {
    return BSP_MPU6050_FIFO_OVERFLOW;
  }

  // MPU6050 可能正在写入，余下不足一帧的字节留给下次读取。
  frames_available = bytes_available / MPU6050_ACCEL_FRAME_BYTES;
  // 积压较多时分批处理，超出本批上限的完整帧仍留在 FIFO 中。
  if (frames_available > BSP_MPU6050_FIFO_MAX_BATCH_FRAMES)
  {
    frames_available = BSP_MPU6050_FIFO_MAX_BATCH_FRAMES;
  }

  // 空 FIFO 返回成功且为零帧，避免读到芯片保留的上一个字节。
  if (frames_available != 0U)
  {
    uint8_t length = (uint8_t)(frames_available * MPU6050_ACCEL_FRAME_BYTES);

    // 芯片在批读期间还能写入，因此读完后再检查一次溢出。
    if ((bsp_soft_i2c_read_registers(bus, MPU6050_I2C_ADDRESS, MPU6050_FIFO_DATA_REGISTER,
                                    bytes, length) == 0U) ||
        (bsp_soft_i2c_read_registers(bus, MPU6050_I2C_ADDRESS, MPU6050_INT_STATUS_REGISTER,
                                    &status, 1U) == 0U))
    {
      return BSP_MPU6050_FIFO_IO_ERROR;
    }
    if ((status & MPU6050_FIFO_OVERFLOW_FLAG) != 0U)
    {
      return BSP_MPU6050_FIFO_OVERFLOW;
    }
  }

  // 每次跨 6 字节取一组三轴，保持 FIFO 中从旧到新的采样顺序。
  for (index = 0U; index < frames_available; index++)
  {
    decode_accel_frame(&bytes[index * MPU6050_ACCEL_FRAME_BYTES], &batch->frames[index]);
  }
  batch->bytes_before_read = bytes_available;
  batch->frame_count = (uint8_t)frames_available;
  return BSP_MPU6050_FIFO_OK;
}
