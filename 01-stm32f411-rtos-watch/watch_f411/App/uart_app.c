#include "uart_app.h"
#include "app_time_sync.h"
#include "usart.h"
#include <stdarg.h>
#include <stdio.h>

/* 三个容量的单位都是字节。任务分批取数据，限制临界区内的复制量。 */
#define UART_DMA_BYTES 128U
#define UART_RING_BYTES 512U
#define UART_BATCH_BYTES 64U

static uint8_t s_dma_data[UART_DMA_BYTES];  // DMA 硬件写入，整个接收期间保持有效。
static uint8_t s_ring_data[UART_RING_BYTES];  // 软件环缓存储区，中断写入，任务读取。
static struct rt_ringbuffer s_rx_ring;  // 记录环缓的存储地址、容量和读写索引。
static uint16_t s_dma_pos;  // 上次搬运结束时的 DMA 写位置，范围 0～127。
static volatile uint8_t s_rx_fault;  // 接收故障后停止把新数据交给环缓。

static uint8_t s_rx_restart_after_stop;

volatile uint32_t g_uart_rx_last_hal_error;
volatile uint32_t g_uart_rx_stop_restarts;
volatile uint32_t g_uart_rx_bytes;  // 从 DMA 位置差观察到的字节数，包含未能入队的字节。
volatile uint32_t g_uart_rx_dropped_bytes;  // 环缓空间不足而未能入队的新字节数。
volatile uint32_t g_uart_rx_errors;  // 启动失败、计数异常或 UART 接收错误的次数。
volatile uint32_t g_stop_uart_blocked_by;
volatile uint32_t g_uart_tx_errors;  // HAL 回显返回失败的次数。

int my_printf(UART_HandleTypeDef *huart, const char *format, ...)
{
  char buffer[96];
  va_list arg;
  int len;

  va_start(arg, format);
  len = vsnprintf(buffer, sizeof(buffer), format, arg);
  va_end(arg);
  // 截断的协议应答不能发出，也不能把负数转换为发送长度。
  if (len < 0 || (size_t)len >= sizeof(buffer) ||
      (len > 0 && HAL_UART_Transmit(huart, (uint8_t *)buffer, (uint16_t)len, 20U) != HAL_OK))
  {
    g_uart_tx_errors++;
    return -1;
  }
  return len;
}

static HAL_StatusTypeDef start_rx_dma(void)
{
  HAL_StatusTypeDef status;

  // 只重置 DMA 游标，软件环缓中已接收的数据继续保留。
  s_dma_pos = 0U;
  s_rx_fault = 0U;
  /* 接收回调依赖 DMA 自动回绕，启动前核对关联句柄和模式。 */
  if (huart1.hdmarx == NULL || huart1.hdmarx->Init.Mode != DMA_CIRCULAR)
  {
    s_rx_fault = 1U;
    g_uart_rx_errors++;
    return HAL_ERROR;
  }
  /* 循环 DMA 在 IDLE、半满或全满事件后继续接收。 */
  status = HAL_UARTEx_ReceiveToIdle_DMA(&huart1, s_dma_data, UART_DMA_BYTES);
  if (status != HAL_OK)
  {
    s_rx_fault = 1U;
    g_uart_rx_errors++;
  }
  return status;
}

HAL_StatusTypeDef uart_rx_start(void)
{
  rt_ringbuffer_init(&s_rx_ring, s_ring_data, UART_RING_BYTES);
  return start_rx_dma();
}

uint8_t uart_rx_pause_for_stop(void)
{
  DMA_HandleTypeDef *dma = huart1.hdmarx;

  taskENTER_CRITICAL();
  if ((huart1.gState != HAL_UART_STATE_READY) || (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_TC) == RESET))
  {
    g_stop_uart_blocked_by = 3U;
    taskEXIT_CRITICAL();
    return 0U;
  }

  if ((s_rx_fault == 0U) && (huart1.RxState == HAL_UART_STATE_BUSY_RX) &&
      ((huart1.Instance->CR3 & USART_CR3_DMAR) != 0U))
  {
    if (HAL_UART_DMAPause(&huart1) != HAL_OK)
    {
      g_stop_uart_blocked_by = 4U;
      taskEXIT_CRITICAL();
      return 0U;
    }
    // 接收正常时保留 DMA 的 NDTR 和软件环缓。
    s_rx_restart_after_stop = 0U;
    CLEAR_BIT(huart1.Instance->CR1, USART_CR1_IDLEIE | USART_CR1_RE);
    g_stop_uart_blocked_by = 0U;
    taskEXIT_CRITICAL();
    return 1U;
  }

  s_rx_fault = 1U;
  CLEAR_BIT(huart1.Instance->CR1, USART_CR1_IDLEIE | USART_CR1_RE);
  taskEXIT_CRITICAL();

  // HAL 终止接收时可能等待 DMA 停稳，必须让 TIM2 超时中断继续运行。
  if ((HAL_UART_AbortReceive(&huart1) != HAL_OK) ||
      ((huart1.Instance->CR3 & USART_CR3_DMAR) != 0U) ||
      ((dma != NULL) && ((dma->Instance->CR & DMA_SxCR_EN) != 0U)))
  {
    SET_BIT(huart1.Instance->CR1, USART_CR1_RE);
    g_stop_uart_blocked_by = 5U;
    return 0U;
  }

  s_rx_restart_after_stop = 1U;
  g_stop_uart_blocked_by = 0U;
  return 1U;
}

void uart_rx_resume_from_stop(void)
{
  taskENTER_CRITICAL();
  if (s_rx_restart_after_stop != 0U)
  {
    s_rx_restart_after_stop = 0U;
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    // 先启动 DMA 再放行接收，避免 RXNE 先于 DMA 就绪。
    if (start_rx_dma() == HAL_OK)
    {
      g_uart_rx_stop_restarts++;
    }
    SET_BIT(huart1.Instance->CR1, USART_CR1_RE);
    taskEXIT_CRITICAL();
    return;
  }

  if ((HAL_UART_DMAResume(&huart1) == HAL_OK) &&
      ((huart1.Instance->CR3 & USART_CR3_DMAR) != 0U) && (s_rx_fault == 0U))
  {
    SET_BIT(huart1.Instance->CR1, USART_CR1_RE | USART_CR1_IDLEIE);
  }
  else
  {
    s_rx_fault = 1U;
    g_uart_rx_errors++;
  }
  taskEXIT_CRITICAL();
}

static void store_rx_bytes(const uint8_t *data, uint16_t length)
{
  rt_size_t stored = rt_ringbuffer_put(&s_rx_ring, data, length);  // 普通 put 保留已排队的字节，返回本批实际入队量。
  g_uart_rx_bytes += length;
  g_uart_rx_dropped_bytes += (uint32_t)(length - stored);
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
  uint32_t remaining;
  uint16_t position;

  (void)size;  // HAL 传入的位置可能来自不同事件，统一按当前 NDTR 计算。
  if (huart != &huart1 || s_rx_fault != 0U)
  {
    return;
  }

  /* USART1 和 DMA2 Stream 2 使用相同的抢占优先级。
   * 统一读取当前 DMA 位置，重合的 HT、TC 和 IDLE 事件只搬运一次。 */
  remaining = __HAL_DMA_GET_COUNTER(huart->hdmarx);  // NDTR 是 DMA 本轮剩余要搬的字节数。
  if (remaining > UART_DMA_BYTES)
  {
    s_rx_fault = 1U;
    g_uart_rx_errors++;
    return;
  }
  /* 转为下一写入下标，数组末尾的位置 128 归一化为 0。 */
  position = (uint16_t)((UART_DMA_BYTES - remaining) % UART_DMA_BYTES);
  __DMB();  // 约束 CPU 的内存访问顺序，再读取 DMA 写入的数据。
  if (position > s_dma_pos)
  {
    store_rx_bytes(&s_dma_data[s_dma_pos], (uint16_t)(position - s_dma_pos));  // 新位置在旧位置之后，直接复制中间这段。
  }
  else if (position < s_dma_pos)
  {
    store_rx_bytes(&s_dma_data[s_dma_pos], (uint16_t)(UART_DMA_BYTES - s_dma_pos));  // 写位置已绕回，先取旧位置到末尾，再取开头到新位置。
    store_rx_bytes(s_dma_data, position);
  }
  s_dma_pos = position;  // 保存下一次计算的起点，重复事件看到同一位置时不会重复搬运。
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart == &huart1)
  {
    g_uart_rx_last_hal_error = HAL_UART_GetError(huart);
    s_rx_fault = 1U;
    g_uart_rx_errors++;
  }
}

void uart_task(uint8_t sync_open)
{
  static uint8_t was_open;
  static uint32_t last_drops;
  static uint32_t last_errors;
  uint8_t data[UART_BATCH_BYTES];
  uint16_t length;

  // GUI 串行处理按键发送、校时和 STOP。跨授权窗口不能执行积压的旧命令。
  taskENTER_CRITICAL();
  if (sync_open != was_open || (sync_open && (last_drops != g_uart_rx_dropped_bytes ||
                                               last_errors != g_uart_rx_errors)))
  {
    rt_ringbuffer_reset(&s_rx_ring);
    app_time_sync_reset();
    was_open = sync_open;
    last_drops = g_uart_rx_dropped_bytes;
    last_errors = g_uart_rx_errors;
  }
  length = (uint16_t)rt_ringbuffer_get(&s_rx_ring, data, sizeof(data));
  taskEXIT_CRITICAL();
  if (length == 0U) return;
  if (sync_open)
  {
    app_time_sync_feed(data, length, HAL_GetTick());
  }
  else if (HAL_UART_Transmit(&huart1, data, length, 20U) != HAL_OK)
  {
    g_uart_tx_errors++;
  }
}
