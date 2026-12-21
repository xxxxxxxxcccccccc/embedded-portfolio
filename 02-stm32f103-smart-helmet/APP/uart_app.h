#ifndef __UART_APP_H__
#define __UART_APP_H__

#include "uart_driver.h"

typedef enum
{
  UART3_WORK_MODE_M100P = 0,
  UART3_WORK_MODE_DEBUG = 1
} uart3_work_mode_t;

typedef void (*uart_app_rx_callback_t)(const uint8_t *data, uint16_t len);

void Uart_Init(void);
uint16_t uart_app_read(uart_dma_ctx_t *ctx, uint8_t *buf, uint16_t max_len);
uint16_t uart_app_read_asr(uint8_t *buf, uint16_t max_len);
void Uart_Relay_Task(void);
void Uart_M100P_SendString(const char *text);
void Uart_Voice_SendString(const char *text);
void Uart3_SetWorkMode(uart3_work_mode_t mode);
uart3_work_mode_t Uart3_GetWorkMode(void);
uint8_t Uart3_IsDebugMode(void);
void Uart3_RegisterDebugRxCallback(uart_app_rx_callback_t callback);
void Uart3_Debug_SendString(const char *text);

#endif
