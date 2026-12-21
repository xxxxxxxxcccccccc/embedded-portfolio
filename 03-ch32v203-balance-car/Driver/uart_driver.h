#ifndef UART_DRIVER_H
#define UART_DRIVER_H

#include <stddef.h>
#include <stdint.h>

void Uart_Driver_Init(uint32_t baudrate);
void Uart_Driver_SetBaudrate(uint32_t baudrate);
void Uart_Driver_Write(const uint8_t *data, size_t length);
size_t Uart_Driver_Read(uint8_t *data, size_t length);
int Uart_Driver_Printf(const char *format, ...);
void Uart_Driver_USART3_IRQHandler(void);
void Uart_Driver_DMA1_Channel3_IRQHandler(void);

#endif
