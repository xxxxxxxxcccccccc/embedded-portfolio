/* SPDX-License-Identifier: GPL-3.0-only */ // 总线引脚及CST816寄存器参照OV-Watch BSP/TOUCH，不复制旧IRQ和延时模块
#include "bsp_touch.h" // 核对公开接口
#include "bsp_soft_i2c.h"
#include "main.h" // CubeMX拥有GPIO配置，BSP使用TOUCH引脚标签
#include <stddef.h> // 使用NULL
volatile uint32_t g_touch_chip_id; // A7寄存器原值，不仅凭此数值证明具体芯片型号
volatile uint32_t g_touch_read_count; // 成功完成运行期寄存器读取次数，单位次
volatile uint32_t g_touch_i2c_failures; // 总线超时或NACK次数，休眠时也可能NACK，不能直接当硬件损坏
volatile uint32_t g_touch_invalid_samples; // 无效手指数或越界坐标次数
#define TOUCH_I2C_ADDRESS 0x15U

static bsp_soft_i2c_t s_touch_bus = {TOUCH_SDA_GPIO_Port, TOUCH_SDA_Pin, TOUCH_SCL_Pin, 0U};
static uint8_t s_ready;

static uint8_t read_registers(uint8_t reg, uint8_t *bytes, uint8_t length)
{
  if (bsp_soft_i2c_read_registers(&s_touch_bus, TOUCH_I2C_ADDRESS, reg, bytes, length) == 0U)
  {
    g_touch_i2c_failures++;
    return 0U;
  }
  return 1U;
}

uint8_t bsp_touch_init(void) // CubeMX已配置引脚，由GUI任务调用一次
{ // 初始化开始
  uint8_t id;

  s_ready = 0U;
  if (bsp_soft_i2c_init(&s_touch_bus) == 0U)
  {
    return 0U;
  }
  HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_RESET); // 参考驱动的PA15硬件复位
  HAL_Delay(10U); // 初始化阶段有限忙等10毫秒
  HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_SET); // 释放复位
  HAL_Delay(100U); // 参考驱动等待100毫秒，之后开始读身份
  if (read_registers(0xA7U, &id, 1U) == 0U) return 0U; // 无应答时不注册输入
  g_touch_chip_id = id; // 保存身份原值供实际型号核对
  if ((id == 0U) || (id == 0xFFU)) return 0U; // 不把明显不可识别值作为初始化通过
  s_ready = 1U; // 允许触摸采样
  return 1U; // 通信初始化成功，器件具体型号仍以实物资料为准
} // 初始化结束
uint8_t bsp_touch_read(bsp_touch_sample_t *sample) // 输出当前按压与坐标，不调用LVGL
{ // 快照读取开始
  uint8_t raw[5]; // 从02开始：手指数、X高低、Y高低
  uint16_t x; // 临时横坐标
  uint16_t y; // 临时纵坐标
  if ((s_ready == 0U) || (sample == NULL)) return 0U; // 拒绝未就绪或空输出
  if (read_registers(0x02U, raw, 5U) == 0U) return 0U; // 不把总线错误解释成有效触摸
  g_touch_read_count++; // 一次完整寄存器块读取完成
  if (raw[0] == 0xFFU) return 0U; // 参考驱动把FF视为睡眠，不将它计为越界或伪造有效松开
  if (raw[0] == 0U) // 无手指是有效松开
  { // 松开快照开始
    sample->pressed = 0U; // 坐标不更新，调用者保留最后有效位置
    return 1U; // 报告有效松开
  } // 松开快照结束
  x = (uint16_t)(((raw[1] & 0x0FU) << 8) | raw[2]); // 解析12位X
  y = (uint16_t)(((raw[3] & 0x0FU) << 8) | raw[4]); // 解析12位Y，不加LCD显存偏移20
  if ((raw[0] != 1U) || (x >= 240U) || (y >= 280U)) // 仅接受单指和当前逻辑屏幕内坐标
  { // 无效采样开始
    g_touch_invalid_samples++; // 保留范围或格式不匹配证据
    return 0U; // 不把非法位置交给LVGL
  } // 无效采样结束
  sample->pressed = 1U; // 当前有单指按下
  sample->x = x; // 提交有效横坐标
  sample->y = y; // 提交有效纵坐标
  return 1U; // 快照有效
} // 快照读取结束
