/* SPDX-License-Identifier: GPL-3.0-only */ // 本轮派生教学代码的许可证标识
#ifndef BSP_LCD_H // 防止板级LCD接口被重复展开
#define BSP_LCD_H // 定义当前头文件保护宏
#include <stdint.h> // 为坐标和RGB565参数提供明确位宽
#define BSP_LCD_WIDTH 240U // 参考屏幕的逻辑宽度，单位像素
#define BSP_LCD_HEIGHT 280U // 参考屏幕的逻辑高度，单位像素
#define BSP_LCD_RED 0xF800U // RGB565红色，红分量占高5位
#define BSP_LCD_GREEN 0x07E0U // RGB565绿色，绿分量占中间6位
#define BSP_LCD_BLUE 0x001FU // RGB565蓝色，蓝分量占低5位
#define BSP_LCD_BLACK 0x0000U // RGB565黑色
#define BSP_LCD_WHITE 0xFFFFU // RGB565白色
#define BSP_LCD_YELLOW 0xFFE0U // 红和绿同时最大得到黄色
uint8_t bsp_lcd_init(void); // 初始化板载LCD，成功返回1，失败返回0
uint8_t bsp_lcd_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color); // 以左上角和宽高定义区域，边界非法或发送失败返回0
void bsp_lcd_set_backlight(uint8_t on); // PB0高为亮、低为灭，不修改LCD显存内容
uint8_t bsp_lcd_write_pixels(uint16_t x, uint16_t y, uint16_t width, uint16_t height, const uint16_t *pixels); // 数组至少width乘height个RGB565像素，同步发送后返回1或0

typedef enum
{
  BSP_LCD_DMA_IDLE,
  BSP_LCD_DMA_BUSY,
  BSP_LCD_DMA_DONE,
  BSP_LCD_DMA_FAILED
} bsp_lcd_dma_state_t;

typedef void (*bsp_lcd_dma_cb_t)(void);

extern volatile uint32_t g_lcd_dma_state;
// 注册 DMA 完成或错误中断通知回调，不反向依赖 RTOS 头文件。
void bsp_lcd_set_dma_done_cb(bsp_lcd_dma_cb_t cb);
// GUI 独占 SPI1，发送结束前保留完整的高字节在前的 RGB565 数据。
uint8_t bsp_lcd_dma_start(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                          const uint8_t *bytes, uint16_t length_bytes);
void bsp_lcd_dma_abort_if_busy(void);
#endif // 结束板级LCD头文件保护
