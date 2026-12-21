#include "uart_app.h"
#include "ws_protocol_app.h"
#include <string.h>

static uart3_work_mode_t uart3_work_mode = UART3_WORK_MODE_M100P;
static uart_app_rx_callback_t uart3_debug_rx_callback = 0;

#define UART_ASR_RX_BUF_SIZE 64U
static uint8_t  uart_asr_rx_buf[UART_ASR_RX_BUF_SIZE];
static volatile uint16_t uart_asr_rx_index;
static volatile uint32_t uart_asr_rx_ticks;

static void uart_app_restart_asr_rx(void)
{
  (void)HAL_UART_AbortReceive(&huart1);
  uart_asr_rx_index = 0U;
  (void)HAL_UART_Receive_IT(&huart1, &uart_asr_rx_buf[0], 1);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance != USART1)
  {
    return;
  }

  uart_asr_rx_ticks = HAL_GetTick();
  if (uart_asr_rx_index < (UART_ASR_RX_BUF_SIZE - 1U))
  {
    uart_asr_rx_index++;
  }
  (void)HAL_UART_Receive_IT(&huart1, &uart_asr_rx_buf[uart_asr_rx_index], 1);
}

static uint8_t uart_app_buffer_has_text(const uint8_t *buf, uint16_t len, const char *text)
{
  uint16_t i;
  uint16_t j;
  uint16_t text_len;

  if ((buf == 0) || (text == 0))
  {
    return 0U;
  }

  text_len = (uint16_t)strlen(text);
  if ((text_len == 0U) || (len < text_len))
  {
    return 0U;
  }

  for (i = 0U; i <= (uint16_t)(len - text_len); i++)
  {
    for (j = 0U; j < text_len; j++)
    {
      if (buf[i + j] != (uint8_t)text[j])
      {
        break;
      }
    }

    if (j == text_len)
    {
      return 1U;
    }
  }

  return 0U;
}

void Uart_Init(void)
{
  uart_asr_rx_index = 0U;
  uart_asr_rx_ticks = 0U;
  (void)HAL_UART_Receive_IT(&huart1, &uart_asr_rx_buf[0], 1);

  uart_driver_init(&uart2_ctx, &huart2, &hdma_usart2_rx);
  uart_driver_init(&uart3_ctx, &huart3, &hdma_usart3_rx);
}

uint16_t uart_app_read(uart_dma_ctx_t *ctx, uint8_t *buf, uint16_t max_len)
{
  uint16_t len;

  if ((ctx == 0) || (buf == 0) || (max_len == 0U))
  {
    return 0U;
  }

  len = (uint16_t)rt_ringbuffer_data_len(&ctx->ring_buffer);
  if (len > max_len)
  {
    len = max_len;
  }

  if (len > 0U)
  {
    (void)rt_ringbuffer_get(&ctx->ring_buffer, buf, len);
  }

  return len;
}

uint16_t uart_app_read_asr(uint8_t *buf, uint16_t max_len)
{
  uint16_t len;

  if ((buf == 0) || (max_len == 0U))
  {
    return 0U;
  }

  if (uart_asr_rx_index == 0U)
  {
    return 0U;
  }

  if ((uint32_t)(HAL_GetTick() - uart_asr_rx_ticks) <= 10U)
  {
    return 0U;
  }

  len = uart_asr_rx_index;
  if (len > max_len)
  {
    len = max_len;
  }

  (void)memcpy(buf, uart_asr_rx_buf, len);
  uart_app_restart_asr_rx();
  return len;
}

void Uart_Relay_Task(void)
{
  uint8_t buf[128];
  uint16_t len;

  len = uart_app_read(&uart3_ctx, buf, sizeof(buf));
  if (len > 0U)
  {
    if (uart3_work_mode == UART3_WORK_MODE_DEBUG)
    {
      if (uart3_debug_rx_callback != 0)
      {
        uart3_debug_rx_callback(buf, len);
      }
    }
    else
    {
      if (uart_app_buffer_has_text(buf, len, "UART3_DEBUG_ON") != 0U)
      {
        Uart3_SetWorkMode(UART3_WORK_MODE_DEBUG);
        Uart3_Debug_SendString("\r\nUART3 DEBUG MODE\r\n1:DHT11 2:MQ2 3:MPU6050 4:MAX30102 5:ALL 6:GPS\r\nsend UART3_NORMAL to return\r\n");
      }
      else
      {
        ws_protocol_app_parse_buffer(buf, len);
      }
    }
  }
}

void Uart_M100P_SendString(const char *text)
{
  if (text == 0)
  {
    return;
  }

  if (uart3_work_mode != UART3_WORK_MODE_M100P)
  {
    return;
  }

  (void)HAL_UART_Transmit(&huart3, (uint8_t *)text, (uint16_t)strlen(text), 0xFF);
}

void Uart_Voice_SendString(const char *text)
{
  if (text == 0)
  {
    return;
  }

  (void)HAL_UART_Transmit(&huart1, (uint8_t *)text, (uint16_t)strlen(text), 0xFF);
}

void Uart3_SetWorkMode(uart3_work_mode_t mode)
{
  uart3_work_mode = mode;
}

uart3_work_mode_t Uart3_GetWorkMode(void)
{
  return uart3_work_mode;
}

uint8_t Uart3_IsDebugMode(void)
{
  return (uart3_work_mode == UART3_WORK_MODE_DEBUG) ? 1U : 0U;
}

void Uart3_RegisterDebugRxCallback(uart_app_rx_callback_t callback)
{
  uart3_debug_rx_callback = callback;
}

void Uart3_Debug_SendString(const char *text)
{
  if (text == 0)
  {
    return;
  }

  (void)HAL_UART_Transmit(&huart3, (uint8_t *)text, (uint16_t)strlen(text), 0xFF);
}
