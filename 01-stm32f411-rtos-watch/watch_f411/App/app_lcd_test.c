/* SPDX-License-Identifier: GPL-3.0-only */ // 本轮派生教学代码随附来源和许可证
#include "app_lcd_test.h" // 核对显示实验公开接口
#include "bsp_lcd.h" // 通过板级接口绘图，不直接操作SPI或GPIO
#include "main.h" // 使用HAL_GetTick测量软件绘制耗时
#include "cmsis_os2.h"
#include <stdint.h> // 为Watch状态和颜色提供明确位宽
volatile uint32_t g_lcd_stage = 0U; // 0未开始，1初始化中，2可运行，3失败待排查
volatile uint32_t g_lcd_phase = 0U; // 0红，1绿，2蓝，3角标图案，4仅关背光，5仅开背光
volatile uint32_t g_lcd_frames = 0U; // 成功绘制整幅测试画面的次数，不把背光开关算作新帧
volatile uint32_t g_lcd_draw_ms = 0U; // 最近一次完整画面的软件绘制耗时，不是外部仪器测得时长
static uint8_t s_next_phase = 0U; // 只由main调用本模块时访问，无任务并发
static const uint16_t s_colors[3] = {BSP_LCD_RED, BSP_LCD_GREEN, BSP_LCD_BLUE}; // 顺序用于验证RGB565颜色与字节顺序

typedef struct // 定义一块图案矩形的私有数据，不创建图形框架
{ // 图案矩形结构开始
  uint16_t x; // 左上角逻辑横坐标，单位像素
  uint16_t y; // 左上角逻辑纵坐标，单位像素
  uint16_t width; // 区域宽度，单位像素
  uint16_t height; // 区域高度，单位像素
  uint16_t color; // RGB565颜色值
} lcd_test_rect_t; // 图案矩形结构结束
static const lcd_test_rect_t s_pattern[] = // 用不对称颜色角标观察坐标方向，不加入字库
{ // 图案数据开始
  {0U, 0U, BSP_LCD_WIDTH, BSP_LCD_HEIGHT, BSP_LCD_BLACK}, // 先清黑整个逻辑区域
  {0U, 0U, BSP_LCD_WIDTH, 4U, BSP_LCD_WHITE}, // 顶部4像素白边
  {0U, BSP_LCD_HEIGHT - 4U, BSP_LCD_WIDTH, 4U, BSP_LCD_WHITE}, // 底部4像素白边
  {0U, 0U, 4U, BSP_LCD_HEIGHT, BSP_LCD_WHITE}, // 左侧4像素白边
  {BSP_LCD_WIDTH - 4U, 0U, 4U, BSP_LCD_HEIGHT, BSP_LCD_WHITE}, // 右侧4像素白边
  {12U, 12U, 32U, 32U, BSP_LCD_RED}, // 逻辑左上角红块，内缩以避开面板圆角
  {BSP_LCD_WIDTH - 44U, 12U, 32U, 32U, BSP_LCD_GREEN}, // 逻辑右上角绿块
  {12U, BSP_LCD_HEIGHT - 44U, 32U, 32U, BSP_LCD_BLUE}, // 逻辑左下角蓝块
  {BSP_LCD_WIDTH - 44U, BSP_LCD_HEIGHT - 44U, 32U, 32U, BSP_LCD_YELLOW}, // 逻辑右下角黄块
}; // 图案数据结束，实物方向由观察结果核对

static uint8_t app_draw_pattern(void) // 按顺序绘制边框与四色角标
{ // 图案绘制开始
  uint32_t index; // 只读矩形表下标
  for (index = 0U; index < sizeof(s_pattern) / sizeof(s_pattern[0]); index++) // 逐块填充，任一失败就停止
  { // 图案循环开始
    const lcd_test_rect_t *rect = &s_pattern[index]; // 获取当前矩形的只读描述
    if (bsp_lcd_fill_rect(rect->x, rect->y, rect->width, rect->height, rect->color) == 0U) // 不忽略驱动返回的失败
    { // 图案失败分支开始
      return 0U; // 向调用者报告当前图案未完成
    } // 图案失败分支结束
  } // 图案循环结束
  return 1U; // 全部矩形本地发送成功，画面仍需用户确认
} // 图案绘制结束

void app_lcd_test_init(void) // GPIO与SPI初始化完成后只调用一次
{ // 实验初始化开始
  g_lcd_stage = 1U; // Watch显示正在执行控制器初始化
  if (bsp_lcd_init() == 0U) // 失败时不进入后续绘制
  { // 初始化失败分支开始
    g_lcd_stage = 3U; // 保留失败状态，主循环仍可更新心跳
    return; // 不自动重试，先依据错误证据排查
  } // 初始化失败分支结束
  s_next_phase = 0U; // 第一幅画面固定为红色
  g_lcd_stage = 2U; // 可以开始测试；背光仍等到红色首帧完成才打开
} // 实验初始化结束

void app_lcd_test_step(void) // 每次推进一个阶段，不要求精密固定帧率
{ // 单步显示实验开始
  uint8_t ok = 1U; // 当前画面操作的返回结果
  uint32_t start_ms; // 本次绘制起点，单位HAL毫秒
  if (g_lcd_stage != 2U) // 未就绪或已经出错时不继续发送
  { // 非运行状态分支开始
    return; // main仍可以调用原心跳，不把错误变成死循环
  } // 非运行状态分支结束
  g_lcd_phase = s_next_phase; // 标明当前执行哪一种观察阶段
  start_ms = HAL_GetTick(); // 绘制耗时从实际调用前开始记录
  if (s_next_phase < 3U) // 前三步依次填充红绿蓝纯色
  { // 纯色分支开始
    ok = bsp_lcd_fill_rect(0U, 0U, BSP_LCD_WIDTH, BSP_LCD_HEIGHT, s_colors[s_next_phase]); // 不申请整帧缓冲，交给BSP逐行发送
  } // 纯色分支结束
  else if (s_next_phase == 3U) // 第四步观察可见区域与坐标方向
  { // 图案分支开始
    ok = app_draw_pattern(); // 黑底白边并绘制四色角标
  } // 图案分支结束
  else if (s_next_phase == 4U) // 第五步只关闭背光，不清空LCD显存
  { // 关背光对照开始
    bsp_lcd_set_backlight(0U); // 黑屏是当前阶段的预期，不是主循环停止
  } // 关背光对照结束
  else // 第六步只重新打开背光，不重发图案像素
  { // 开背光对照开始
    bsp_lcd_set_backlight(1U); // 如果显存仍保持，应再次看到上一幅角标图案
  } // 开背光对照结束
  if (ok == 0U) // 任一绘制失败后保存证据并停止后续绘制
  { // 绘制失败处理开始
    g_lcd_stage = 3U; // Watch保留失败状态
    bsp_lcd_set_backlight(0U); // 避免把未完成的画面当作成功结果
    return; // 返回main，心跳仍然有机会更新
  } // 绘制失败处理结束
  if (s_next_phase < 4U) // 仅真正发送新画面时更新帧数和耗时
  { // 画面统计开始
    g_lcd_draw_ms = HAL_GetTick() - start_ms; // 无符号差值记录本次软件耗时
    g_lcd_frames++; // 每幅完整画面计数一次，不按底层矩形个数计数
    bsp_lcd_set_backlight(1U); // 首帧完整后开背光，之后保持可见
  } // 画面统计结束
  s_next_phase = (uint8_t)((s_next_phase + 1U) % 6U); // 六阶段循环，便于反复观察而不需要按键或串口
} // 单步显示实验结束

#define LCD_DMA_TEST_ROWS 10U
#define LCD_DMA_TEST_Y ((BSP_LCD_HEIGHT - LCD_DMA_TEST_ROWS) / 2U)
#define LCD_DMA_TEST_TIMEOUT_MS 100U

uint8_t app_lcd_dma_test_run(void)
{
  // DMA 发送期间数据仍须有效，缓冲不占用 GUI 任务栈。
  static uint8_t strip[BSP_LCD_WIDTH * LCD_DMA_TEST_ROWS * 2U];
  uint32_t i;
  uint32_t start_ms;

  if (bsp_lcd_fill_rect(0U, 0U, BSP_LCD_WIDTH, BSP_LCD_HEIGHT, BSP_LCD_BLACK) == 0U)
  {
    return 0U;
  }

  for (i = 0U; i < sizeof(strip); i += 2U)
  {
    strip[i] = (uint8_t)(BSP_LCD_RED >> 8);
    strip[i + 1U] = (uint8_t)BSP_LCD_RED;
  }
  if (bsp_lcd_dma_start(0U, LCD_DMA_TEST_Y, BSP_LCD_WIDTH, LCD_DMA_TEST_ROWS,
                        strip, sizeof(strip)) == 0U)
  {
    return 0U;
  }

  start_ms = HAL_GetTick();
  while (g_lcd_dma_state == BSP_LCD_DMA_BUSY)
  {
    if ((HAL_GetTick() - start_ms) >= LCD_DMA_TEST_TIMEOUT_MS)
    {
      bsp_lcd_dma_abort_if_busy();
      break;
    }
    osDelay(1U);
  }
  if (g_lcd_dma_state != BSP_LCD_DMA_DONE)
  {
    return 0U;
  }

  bsp_lcd_set_backlight(1U);
  osDelay(osKernelGetTickFreq() * 2U);
  return 1U;
}
