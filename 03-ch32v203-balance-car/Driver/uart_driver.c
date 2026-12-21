#include "uart_driver.h"

#include <stdarg.h>
#include <stdio.h>

#include "ch32v20x_conf.h"
#include "ring_buffer.h"

#define UART_FORMAT_BUFFER_SIZE 128U
#define UART_RX_DMA_BUFFER_SIZE 64U
#define UART_RX_RING_BUFFER_SIZE 256U
#define UART3_RX_DMA_CHANNEL DMA1_Channel3
#define UART3_RX_DMA_TC_FLAG DMA1_FLAG_TC3

static uint8_t uart_rx_dma_buffer[UART_RX_DMA_BUFFER_SIZE];
static uint8_t uart_rx_ring_buffer_pool[UART_RX_RING_BUFFER_SIZE];
static RingBuffer_t uart_rx_ring_buffer;

static void Uart_Driver_GPIO_Init(void);
static void Uart_Driver_USART_Init(uint32_t baudrate);
static void Uart_Driver_NVIC_Init(void);
static void Uart_Driver_RestartRxDma(void);
static void Uart_Driver_CommitRxDmaData(void);

void Uart_Driver_Init(uint32_t baudrate)
{
    RingBuffer_Init(&uart_rx_ring_buffer, uart_rx_ring_buffer_pool, UART_RX_RING_BUFFER_SIZE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

    Uart_Driver_GPIO_Init();
    Uart_Driver_USART_Init(baudrate);
    Uart_Driver_NVIC_Init();

    USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);
    USART_Cmd(USART3, ENABLE);
}

void Uart_Driver_SetBaudrate(uint32_t baudrate)
{
    while(USART_GetFlagStatus(USART3, USART_FLAG_TC) == RESET)
    {
    }

    USART_Cmd(USART3, DISABLE);
    Uart_Driver_USART_Init(baudrate);
    USART_Cmd(USART3, ENABLE);
}

static void Uart_Driver_GPIO_Init(void)
{
    GPIO_InitTypeDef gpio_init = {0};

    gpio_init.GPIO_Pin = GPIO_Pin_10;
    gpio_init.GPIO_Speed = GPIO_Speed_50MHz;
    gpio_init.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &gpio_init);

    gpio_init.GPIO_Pin = GPIO_Pin_11;
    gpio_init.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOB, &gpio_init);
}

static void Uart_Driver_USART_Init(uint32_t baudrate)
{
    USART_InitTypeDef usart_init = {0};

    usart_init.USART_BaudRate = baudrate;
    usart_init.USART_WordLength = USART_WordLength_8b;
    usart_init.USART_StopBits = USART_StopBits_1;
    usart_init.USART_Parity = USART_Parity_No;
    usart_init.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    usart_init.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(USART3, &usart_init);
}

static void Uart_Driver_NVIC_Init(void)
{
    NVIC_InitTypeDef nvic_init = {0};

    nvic_init.NVIC_IRQChannel = USART3_IRQn;
    nvic_init.NVIC_IRQChannelPreemptionPriority = 1U;
    nvic_init.NVIC_IRQChannelSubPriority = 0U;
    nvic_init.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic_init);
}

static void Uart_Driver_RestartRxDma(void)
{
    DMA_Cmd(UART3_RX_DMA_CHANNEL, DISABLE);
    DMA_SetCurrDataCounter(UART3_RX_DMA_CHANNEL, UART_RX_DMA_BUFFER_SIZE);
    DMA_ClearFlag(UART3_RX_DMA_TC_FLAG);
    DMA_Cmd(UART3_RX_DMA_CHANNEL, ENABLE);
}

static void Uart_Driver_CommitRxDmaData(void)
{
    size_t received_length;

    DMA_Cmd(UART3_RX_DMA_CHANNEL, DISABLE);
    received_length = UART_RX_DMA_BUFFER_SIZE - DMA_GetCurrDataCounter(UART3_RX_DMA_CHANNEL);
    if(received_length > 0U)
    {
        RingBuffer_Write(&uart_rx_ring_buffer, uart_rx_dma_buffer, received_length);
    }
    Uart_Driver_RestartRxDma();
}

void Uart_Driver_Write(const uint8_t *data, size_t length)
{
    size_t index;

    if(data == NULL)
    {
        return;
    }

    for(index = 0; index < length; ++index)
    {
        while(USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET)
        {
        }
        USART_SendData(USART3, data[index]);
    }
}

size_t Uart_Driver_Read(uint8_t *data, size_t length)
{
    return RingBuffer_Read(&uart_rx_ring_buffer, data, length);
}

int Uart_Driver_Printf(const char *format, ...)
{
    char buffer[UART_FORMAT_BUFFER_SIZE];
    va_list arguments;
    int formatted_length;
    size_t transmit_length;

    if(format == NULL)
    {
        return -1;
    }

    va_start(arguments, format);
    formatted_length = vsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);

    if(formatted_length < 0)
    {
        return formatted_length;
    }

    transmit_length = (size_t)formatted_length;
    if(transmit_length >= sizeof(buffer))
    {
        transmit_length = sizeof(buffer) - 1U;
    }

    Uart_Driver_Write((const uint8_t *)buffer, transmit_length);
    return (int)transmit_length;
}

void Uart_Driver_USART3_IRQHandler(void)
{
    volatile uint16_t clear_value;
    uint8_t received_byte;

    if(USART_GetITStatus(USART3, USART_IT_RXNE) != RESET)
    {
        received_byte = (uint8_t)USART_ReceiveData(USART3);
        RingBuffer_Write(&uart_rx_ring_buffer, &received_byte, 1U);
    }

    if(USART_GetITStatus(USART3, USART_IT_IDLE) != RESET)
    {
        clear_value = USART3->STATR;
        clear_value = USART3->DATAR;
        (void)clear_value;

        Uart_Driver_CommitRxDmaData();
    }
}

void Uart_Driver_DMA1_Channel3_IRQHandler(void)
{
    if(DMA_GetITStatus(DMA1_IT_TC3) != RESET)
    {
        DMA_ClearITPendingBit(DMA1_IT_TC3);
        Uart_Driver_CommitRxDmaData();
    }
}
