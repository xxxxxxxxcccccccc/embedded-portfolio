/* SPDX-License-Identifier: GPL-3.0-only */ // 本教学驱动沿用参考项目许可证，详见同目录上级README与LICENSE
#include "bsp_lcd.h" // 核对本模块公开接口和屏幕尺寸
#include "main.h" // 使用CubeMX生成的LCD引脚标签及HAL定义
#include "spi.h" // 引用CubeMX生成的唯一SPI1句柄
#include <stddef.h> // 为无参数命令使用NULL
#define LCD_Y_OFFSET 20U // 参考lcd.c的OFFSET_Y，把逻辑行映射到控制器显存行
#define LCD_SPI_TIMEOUT_MS 100U // 每次阻塞发送的最大等待，单位毫秒
volatile uint32_t g_lcd_spi_errors = 0U; // 累计HAL发送失败次数，仅供Watch观察
volatile uint32_t g_lcd_last_hal_status = HAL_OK; // 保存最近一次HAL发送返回值，不能代替屏幕应答
volatile uint32_t g_lcd_last_command = 0U; // 记录最近准备发送的LCD命令，便于黑屏定位
static uint8_t s_line_bytes[BSP_LCD_WIDTH * 2U]; // BSP独占480字节行缓冲；本轮只有main单一调用者
volatile uint32_t g_lcd_dma_state = BSP_LCD_DMA_IDLE;
static bsp_lcd_dma_cb_t s_dma_done_cb;
static uint8_t s_ready = 0U; // 仅完整初始化成功后允许填充窗口

typedef struct // 一条初始化命令及其参数描述，只保存在只读区
{ // 初始化命令结构开始
  uint8_t command; // ST7789命令字
  uint8_t length; // 参数字节数，最大14
  uint8_t data[14]; // 参数序列，按原驱动顺序发送
  uint16_t delay_ms; // 命令完成后的等待时间，单位毫秒
} lcd_init_command_t; // 结束私有命令结构定义
static const lcd_init_command_t s_init_commands[] = // 改编自OV-Watch的LCD_Init，USE_HORIZONTAL固定为0
{ // 原初始化命令表开始
  {0x11U, 0U, {0U}, 120U}, // 沿用参考初始化命令0x11及其参数和等待时间
  {0x36U, 1U, {0x00U}, 0U}, // 沿用参考初始化命令0x36及其参数和等待时间
  {0x3AU, 1U, {0x05U}, 0U}, // 沿用参考初始化命令0x3A及其参数和等待时间
  {0xB2U, 5U, {0x0CU, 0x0CU, 0x00U, 0x33U, 0x33U}, 0U}, // 沿用参考初始化命令0xB2及其参数和等待时间
  {0xB7U, 1U, {0x35U}, 0U}, // 沿用参考初始化命令0xB7及其参数和等待时间
  {0xBBU, 1U, {0x19U}, 0U}, // 沿用参考初始化命令0xBB及其参数和等待时间
  {0xC0U, 1U, {0x2CU}, 0U}, // 沿用参考初始化命令0xC0及其参数和等待时间
  {0xC2U, 1U, {0x01U}, 0U}, // 沿用参考初始化命令0xC2及其参数和等待时间
  {0xC3U, 1U, {0x12U}, 0U}, // 沿用参考初始化命令0xC3及其参数和等待时间
  {0xC4U, 1U, {0x20U}, 0U}, // 沿用参考初始化命令0xC4及其参数和等待时间
  {0xC6U, 1U, {0x0FU}, 0U}, // 沿用参考初始化命令0xC6及其参数和等待时间
  {0xD0U, 2U, {0xA4U, 0xA1U}, 0U}, // 沿用参考初始化命令0xD0及其参数和等待时间
  {0xE0U, 14U, {0xD0U, 0x04U, 0x0DU, 0x11U, 0x13U, 0x2BU, 0x3FU, 0x54U, 0x4CU, 0x18U, 0x0DU, 0x0BU, 0x1FU, 0x23U}, 0U}, // 沿用参考初始化命令0xE0及其参数和等待时间
  {0xE1U, 14U, {0xD0U, 0x04U, 0x0CU, 0x11U, 0x13U, 0x2CU, 0x3FU, 0x44U, 0x51U, 0x2FU, 0x1FU, 0x1FU, 0x20U, 0x23U}, 0U}, // 沿用参考初始化命令0xE1及其参数和等待时间
  {0x21U, 0U, {0U}, 0U}, // 沿用参考初始化命令0x21及其参数和等待时间
  {0x29U, 0U, {0U}, 0U}, // 沿用参考初始化命令0x29及其参数和等待时间
}; // 原初始化命令表结束，不包含原工程的RTOS或PWM依赖

static uint8_t lcd_transmit(const uint8_t *data, uint16_t length) // 发送有界字节块，所有调用都在main上下文
{ // HAL适配函数开始
  HAL_StatusTypeDef status = HAL_SPI_Transmit(&hspi1, (uint8_t *)data, length, LCD_SPI_TIMEOUT_MS); // 旧HAL接口参数不带const，已核对发送实现不改写载荷
  g_lcd_last_hal_status = (uint32_t)status; // 保存这次本地发送状态
  if (status != HAL_OK) // HAL_BUSY、HAL_ERROR、HAL_TIMEOUT都按失败退出
  { // 失败分支开始
    g_lcd_spi_errors++; // 保留故障证据，不默默吞掉失败
    return 0U; // 告知上层停止本次初始化或绘制
  } // 失败分支结束
  return 1U; // 本地发送完成，屏幕是否接收仍需观察实际画面
} // HAL适配函数结束

static uint8_t lcd_command(uint8_t command, const uint8_t *data, uint16_t length) // 在同一次片选中发送命令及可选参数
{ // 命令事务开始
  uint8_t ok; // 记录命令和参数的发送结果
  g_lcd_last_command = command; // 写入可观察的命令进度
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET); // 低电平选中LCD
  HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_RESET); // DC低表示随后字节是命令
  ok = lcd_transmit(&command, 1U); // 先发送一个命令字节
  HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_SET); // 后续参数或像素使用数据状态
  if ((ok != 0U) && (length != 0U)) // 命令成功且存在参数时才继续
  { // 参数发送分支开始
    ok = lcd_transmit(data, length); // 发送命令参数，失败直接向上传递
  } // 参数发送分支结束
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET); // 无论成功失败，都释放本次片选
  return ok; // 返回完整命令事务结果
} // 命令事务结束

static uint8_t lcd_set_window(uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
  uint16_t x_end = (uint16_t)(x + width - 1U);
  uint16_t y_start = (uint16_t)(y + LCD_Y_OFFSET);
  uint16_t y_end = (uint16_t)(y_start + height - 1U);
  uint8_t address[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x_end >> 8), (uint8_t)x_end};

  if (lcd_command(0x2AU, address, sizeof(address)) == 0U)
  {
    return 0U;
  }
  address[0] = (uint8_t)(y_start >> 8);
  address[1] = (uint8_t)y_start;
  address[2] = (uint8_t)(y_end >> 8);
  address[3] = (uint8_t)y_end;
  return lcd_command(0x2BU, address, sizeof(address));
}

static uint8_t lcd_begin_pixel_write(void)
{
  uint8_t command = 0x2CU;
  uint8_t ok;

  g_lcd_last_command = command;
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_RESET);
  ok = lcd_transmit(&command, 1U);
  HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_SET);
  if (ok == 0U)
  {
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  }
  return ok;
}

void bsp_lcd_set_backlight(uint8_t on) // 本轮用GPIO控制固定亮灭，暂不引入TIM3 PWM
{ // 背光控制开始
  HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, (on != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET); // 控制背光，不向SPI发送任何像素
} // 背光控制结束

uint8_t bsp_lcd_init(void) // 只在GPIO和SPI1初始化之后调用
{ // LCD初始化开始
  uint32_t index; // 初始化表的遍历下标
  s_ready = 0U; // 初始化中禁止绘制
  bsp_lcd_set_backlight(0U); // 首帧完成前关背光，避免显示随机显存
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET); // 先让片选处于释放状态
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET); // 硬件复位LCD，不复位STM32
  HAL_Delay(100U); // 沿用原驱动的复位低电平保持时间
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET); // 释放屏幕复位
  HAL_Delay(100U); // 等待复位释放后控制器稳定
  for (index = 0U; index < sizeof(s_init_commands) / sizeof(s_init_commands[0]); index++) // 顺序执行参考初始化表
  { // 初始化表循环开始
    const lcd_init_command_t *entry = &s_init_commands[index]; // 当前只读表项，仅在本次循环使用
    if (lcd_command(entry->command, entry->data, entry->length) == 0U) // 某条命令失败就停止，不继续假装初始化成功
    { // 初始化失败分支开始
      return 0U; // 背光保持关闭，App将记录错误状态
    } // 初始化失败分支结束
    if (entry->delay_ms != 0U) // 只对有等待要求的表项进行延时
    { // 命令等待分支开始
      HAL_Delay(entry->delay_ms); // 例如退出睡眠后的120ms，沿用参考时序
    } // 命令等待分支结束
  } // 初始化表循环结束
  s_ready = 1U; // 所有本地命令发送完成后开放绘制
  return 1U; // 仍需要实际画面确认面板匹配
} // LCD初始化结束

uint8_t bsp_lcd_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color) // 按逻辑坐标填充RGB565矩形
{ // 矩形填充开始
  uint16_t index; // 填行缓冲和发送行的局部循环下标
  uint8_t ok = 1U; // 像素发送结果，任一行失败就退出
  if ((s_ready == 0U) || (width == 0U) || (height == 0U)) // 未初始化或空矩形不访问SPI
  { // 状态和空区域检查开始
    return 0U; // 调用者可观察失败，不截断成另一个区域
  } // 状态和空区域检查结束
  if (((uint32_t)x + width > BSP_LCD_WIDTH) || ((uint32_t)y + height > BSP_LCD_HEIGHT)) // 加法先扩宽，防止窄整数回绕绕过边界检查
  { // 越界检查开始
    return 0U; // 拒绝非法窗口，不让图像写到未知显存区域
  } // 越界检查结束
  if (lcd_set_window(x, y, width, height) == 0U)
  {
    return 0U;
  }
  for (index = 0U; index < width; index++) // 将同一种颜色展开成一行像素字节
  { // 行缓冲准备开始
    s_line_bytes[index * 2U] = (uint8_t)(color >> 8); // RGB565高字节先发，红色为F8
    s_line_bytes[index * 2U + 1U] = (uint8_t)color; // RGB565低字节后发，红色为00
  } // 行缓冲准备结束
  if (lcd_begin_pixel_write() == 0U)
  {
    return 0U;
  }
  for (index = 0U; (index < height) && (ok != 0U); index++) // 每次只发送一行，不把134400字节窄化传给HAL
  { // 像素行发送开始
    ok = lcd_transmit(s_line_bytes, (uint16_t)(width * 2U)); // 一行最多480字节，缓冲由BSP独占且阻塞发送结束后才复用
  } // 像素行发送结束
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET); // 成功或失败都释放片选
  return ok; // 将完整矩形是否发送成功返回给App
} // 矩形填充结束

uint8_t bsp_lcd_write_pixels(uint16_t x, uint16_t y, uint16_t width, uint16_t height, const uint16_t *pixels) // 按行主序发送RGB565像素数组，调用者保证至少width乘height个像素
{ // 矩形填充开始
  uint16_t index; // 填行缓冲和发送行的局部循环下标
  uint8_t ok = 1U; // 像素发送结果，任一行失败就退出
  if ((pixels == NULL) || (s_ready == 0U) || (width == 0U) || (height == 0U)) // 未初始化或空矩形不访问SPI
  { // 状态和空区域检查开始
    return 0U; // 调用者可观察失败，不截断成另一个区域
  } // 状态和空区域检查结束
  if (((uint32_t)x + width > BSP_LCD_WIDTH) || ((uint32_t)y + height > BSP_LCD_HEIGHT)) // 加法先扩宽，防止窄整数回绕绕过边界检查
  { // 越界检查开始
    return 0U; // 拒绝非法窗口，不让图像写到未知显存区域
  } // 越界检查结束
  if (lcd_set_window(x, y, width, height) == 0U)
  {
    return 0U;
  }
  if (lcd_begin_pixel_write() == 0U)
  {
    return 0U;
  }
  for (index = 0U; (index < height) && (ok != 0U); index++) // 每次只发送一行，不把134400字节窄化传给HAL
  { // 像素行发送开始
    uint16_t column; // 当前行中需要打包的像素列
    for (column = 0U; column < width; column++) // 每行分别读取调用者的连续RGB565像素
    { // 像素打包开始
      uint16_t pixel = pixels[(uint32_t)index * width + column]; // 行主序索引，偏移先扩展到32位
      s_line_bytes[column * 2U] = (uint8_t)(pixel >> 8); // 高字节先发，避免STM32小端内存顺序影响颜色
      s_line_bytes[column * 2U + 1U] = (uint8_t)pixel; // 低字节后发
    } // 像素打包结束
    ok = lcd_transmit(s_line_bytes, (uint16_t)(width * 2U)); // 一行最多480字节，缓冲由BSP独占且阻塞发送结束后才复用
  } // 像素行发送结束
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET); // 成功或失败都释放片选
  return ok; // 将完整矩形是否发送成功返回给App
} // 矩形填充结束

uint8_t bsp_lcd_dma_start(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                          const uint8_t *bytes, uint16_t length_bytes)
{
  HAL_StatusTypeDef status;

  if (g_lcd_dma_state == BSP_LCD_DMA_BUSY)
  {
    return 0U;
  }
  if ((s_ready == 0U) || (bytes == NULL) || (width == 0U) || (height == 0U) ||
      ((uint32_t)x + width > BSP_LCD_WIDTH) || ((uint32_t)y + height > BSP_LCD_HEIGHT) ||
      ((uint32_t)width * height * 2U != length_bytes))
  {
    g_lcd_last_hal_status = HAL_ERROR;
    g_lcd_dma_state = BSP_LCD_DMA_FAILED;
    return 0U;
  }
  if ((lcd_set_window(x, y, width, height) == 0U) || (lcd_begin_pixel_write() == 0U))
  {
    g_lcd_dma_state = BSP_LCD_DMA_FAILED;
    return 0U;
  }

  // 先发布传输状态，DMA 完成中断可能在启动函数返回之前到达。
  g_lcd_last_hal_status = HAL_OK;
  g_lcd_dma_state = BSP_LCD_DMA_BUSY;
  status = HAL_SPI_Transmit_DMA(&hspi1, bytes, length_bytes);
  if (status != HAL_OK)
  {
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    g_lcd_last_hal_status = (uint32_t)status;
    g_lcd_spi_errors++;
    g_lcd_dma_state = BSP_LCD_DMA_FAILED;
    return 0U;
  }
  return 1U;
}

void bsp_lcd_set_dma_done_cb(bsp_lcd_dma_cb_t cb)
{
  s_dma_done_cb = cb;
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
  if ((hspi == &hspi1) && (g_lcd_dma_state == BSP_LCD_DMA_BUSY))
  {
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    g_lcd_dma_state = BSP_LCD_DMA_DONE;
    if (s_dma_done_cb != NULL)
    {
      s_dma_done_cb();
    }
  }
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
  if ((hspi == &hspi1) && (g_lcd_dma_state == BSP_LCD_DMA_BUSY))
  {
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    g_lcd_last_hal_status = HAL_ERROR;
    g_lcd_spi_errors++;
    g_lcd_dma_state = BSP_LCD_DMA_FAILED;
    if (s_dma_done_cb != NULL)
    {
      s_dma_done_cb();
    }
  }
}

void bsp_lcd_dma_abort_if_busy(void)
{
  // 排除 DMA 完成回调，同时保留 HAL 毫秒时基供中止过程使用。
  HAL_NVIC_DisableIRQ(DMA2_Stream3_IRQn);
  if (g_lcd_dma_state == BSP_LCD_DMA_BUSY)
  {
    HAL_StatusTypeDef status = HAL_SPI_Abort(&hspi1);
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    g_lcd_last_hal_status = (status == HAL_OK) ? HAL_TIMEOUT : (uint32_t)status;
    g_lcd_spi_errors++;
    g_lcd_dma_state = BSP_LCD_DMA_FAILED;
  }
  HAL_NVIC_EnableIRQ(DMA2_Stream3_IRQn);
}
