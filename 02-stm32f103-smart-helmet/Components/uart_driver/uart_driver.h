#ifndef __UART_DRIVER_H__
#define __UART_DRIVER_H__

#include "main.h"
#include "usart.h"
#include "ringbuffer.h"

#define UART_DMA_BUFFER_SIZE 128U

typedef struct
{
  UART_HandleTypeDef *huart;
  DMA_HandleTypeDef *hdma_rx;
  struct rt_ringbuffer ring_buffer;
  uint8_t ring_buffer_pool[UART_DMA_BUFFER_SIZE];
  uint8_t dma_rx_buffer[UART_DMA_BUFFER_SIZE];
} uart_dma_ctx_t;

extern uart_dma_ctx_t uart1_ctx;
extern uart_dma_ctx_t uart2_ctx;
extern uart_dma_ctx_t uart3_ctx;

extern DMA_HandleTypeDef hdma_usart1_rx;
extern DMA_HandleTypeDef hdma_usart2_rx;
extern DMA_HandleTypeDef hdma_usart3_rx;

void uart_driver_init(uart_dma_ctx_t *ctx, UART_HandleTypeDef *huart, DMA_HandleTypeDef *hdma_rx);
int Uart_Printf(UART_HandleTypeDef *huart, const char *format, ...);

#endif
