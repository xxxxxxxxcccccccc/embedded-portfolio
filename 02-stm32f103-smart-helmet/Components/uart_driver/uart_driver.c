#include "uart_driver.h"
#include <stdarg.h>
#include <string.h>

uart_dma_ctx_t uart1_ctx;
uart_dma_ctx_t uart2_ctx;
uart_dma_ctx_t uart3_ctx;

void uart_driver_init(uart_dma_ctx_t *ctx, UART_HandleTypeDef *huart, DMA_HandleTypeDef *hdma_rx)
{
  if ((ctx == 0) || (huart == 0) || (hdma_rx == 0))
  {
    return;
  }

  ctx->huart = huart;
  ctx->hdma_rx = hdma_rx;
  rt_ringbuffer_init(&ctx->ring_buffer, ctx->ring_buffer_pool, (rt_int16_t)UART_DMA_BUFFER_SIZE);
  (void)HAL_UARTEx_ReceiveToIdle_DMA(huart, ctx->dma_rx_buffer, UART_DMA_BUFFER_SIZE);
  __HAL_DMA_DISABLE_IT(hdma_rx, DMA_IT_HT);
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
  uart_dma_ctx_t *ctx = 0;

  if (huart->Instance == USART1)
  {
    ctx = &uart1_ctx;
  }
  else if (huart->Instance == USART2)
  {
    ctx = &uart2_ctx;
  }
  else if (huart->Instance == USART3)
  {
    ctx = &uart3_ctx;
  }
  else
  {
    return;
  }

  (void)HAL_UART_DMAStop(huart);
  (void)rt_ringbuffer_put(&ctx->ring_buffer, ctx->dma_rx_buffer, Size);
  (void)memset(ctx->dma_rx_buffer, 0, sizeof(ctx->dma_rx_buffer));
  (void)HAL_UARTEx_ReceiveToIdle_DMA(huart, ctx->dma_rx_buffer, UART_DMA_BUFFER_SIZE);
  __HAL_DMA_DISABLE_IT(ctx->hdma_rx, DMA_IT_HT);
}

int Uart_Printf(UART_HandleTypeDef *huart, const char *format, ...)
{
  char buffer[512];
  va_list arg;
  int len;

  va_start(arg, format);
  len = vsnprintf(buffer, sizeof(buffer), format, arg);
  va_end(arg);

  if (len > 0)
  {
    (void)HAL_UART_Transmit(huart, (uint8_t *)buffer, (uint16_t)len, 0xFF);
  }

  return len;
}
