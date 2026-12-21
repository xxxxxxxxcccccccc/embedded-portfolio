#include "i2c_driver.h"

#include "ch32v20x_conf.h"

#define I2C_DRIVER_TIMEOUT 100000U

static uint8_t I2c_Driver_WaitEvent(uint32_t event)
{
    uint32_t timeout = I2C_DRIVER_TIMEOUT;

    while(I2C_CheckEvent(I2C1, event) != READY)
    {
        if(timeout == 0U)
        {
            return 1U;
        }
        --timeout;
    }

    return 0U;
}

static uint8_t I2c_Driver_WaitFlagClear(uint32_t flag)
{
    uint32_t timeout = I2C_DRIVER_TIMEOUT;

    while(I2C_GetFlagStatus(I2C1, flag) != RESET)
    {
        if(timeout == 0U)
        {
            return 1U;
        }
        --timeout;
    }

    return 0U;
}

void I2c_Driver_Init(void)
{
    GPIO_InitTypeDef gpio_init = {0};
    I2C_InitTypeDef i2c_init = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1, ENABLE);

    gpio_init.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
    gpio_init.GPIO_Speed = GPIO_Speed_50MHz;
    gpio_init.GPIO_Mode = GPIO_Mode_AF_OD;
    GPIO_Init(GPIOB, &gpio_init);

    I2C_DeInit(I2C1);
    i2c_init.I2C_ClockSpeed = 400000U;
    i2c_init.I2C_Mode = I2C_Mode_I2C;
    i2c_init.I2C_DutyCycle = I2C_DutyCycle_2;
    i2c_init.I2C_OwnAddress1 = 0x00;
    i2c_init.I2C_Ack = I2C_Ack_Enable;
    i2c_init.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;
    I2C_Init(I2C1, &i2c_init);
    I2C_Cmd(I2C1, ENABLE);
}

uint8_t I2c_Driver_WriteReg(uint8_t dev_addr, uint8_t reg_addr, const uint8_t *data, size_t length)
{
    size_t index;

    if((data == NULL) || (length == 0U))
    {
        return 1U;
    }

    if(I2c_Driver_WaitFlagClear(I2C_FLAG_BUSY) != 0U)
    {
        return 1U;
    }

    I2C_GenerateSTART(I2C1, ENABLE);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT) != 0U)
    {
        return 1U;
    }

    I2C_Send7bitAddress(I2C1, dev_addr << 1, I2C_Direction_Transmitter);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED) != 0U)
    {
        I2C_GenerateSTOP(I2C1, ENABLE);
        return 1U;
    }

    I2C_SendData(I2C1, reg_addr);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_BYTE_TRANSMITTED) != 0U)
    {
        I2C_GenerateSTOP(I2C1, ENABLE);
        return 1U;
    }

    for(index = 0U; index < length; ++index)
    {
        I2C_SendData(I2C1, data[index]);
        if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_BYTE_TRANSMITTED) != 0U)
        {
            I2C_GenerateSTOP(I2C1, ENABLE);
            return 1U;
        }
    }

    I2C_GenerateSTOP(I2C1, ENABLE);
    return 0U;
}

uint8_t I2c_Driver_ReadReg(uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, size_t length)
{
    size_t index;

    if((data == NULL) || (length == 0U))
    {
        return 1U;
    }

    if(I2c_Driver_WaitFlagClear(I2C_FLAG_BUSY) != 0U)
    {
        return 1U;
    }

    I2C_AcknowledgeConfig(I2C1, ENABLE);
    I2C_GenerateSTART(I2C1, ENABLE);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT) != 0U)
    {
        return 1U;
    }

    I2C_Send7bitAddress(I2C1, dev_addr << 1, I2C_Direction_Transmitter);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED) != 0U)
    {
        I2C_GenerateSTOP(I2C1, ENABLE);
        return 1U;
    }

    I2C_SendData(I2C1, reg_addr);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_BYTE_TRANSMITTED) != 0U)
    {
        I2C_GenerateSTOP(I2C1, ENABLE);
        return 1U;
    }

    I2C_GenerateSTART(I2C1, ENABLE);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT) != 0U)
    {
        return 1U;
    }

    I2C_Send7bitAddress(I2C1, dev_addr << 1, I2C_Direction_Receiver);
    if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED) != 0U)
    {
        I2C_GenerateSTOP(I2C1, ENABLE);
        return 1U;
    }

    for(index = 0U; index < length; ++index)
    {
        if(index == (length - 1U))
        {
            I2C_AcknowledgeConfig(I2C1, DISABLE);
            I2C_GenerateSTOP(I2C1, ENABLE);
        }

        if(I2c_Driver_WaitEvent(I2C_EVENT_MASTER_BYTE_RECEIVED) != 0U)
        {
            I2C_GenerateSTOP(I2C1, ENABLE);
            I2C_AcknowledgeConfig(I2C1, ENABLE);
            return 1U;
        }

        data[index] = I2C_ReceiveData(I2C1);
    }

    I2C_AcknowledgeConfig(I2C1, ENABLE);
    return 0U;
}
