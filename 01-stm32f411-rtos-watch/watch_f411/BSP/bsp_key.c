#include "bsp_key.h"
#include "main.h"


volatile uint32_t key_val = 0; // 当前按键状态，1表示按下，0表示未按下
volatile uint32_t key_old = 0; // 上一次按键状态，1表示按下，0表示未按下
volatile uint32_t key_down = 0; // 按键按下事件，1表示按下，0表示未按下
volatile uint32_t key_up = 0; // 按键抬起事件，1表示抬起，0表示未抬起

uint8_t key_read(void)
{
    uint8_t temp = 0;
    if(HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) == GPIO_PIN_RESET)
    {
        temp = 1; // KEY1按下
    }
    if(HAL_GPIO_ReadPin(KEY2_GPIO_Port, KEY2_Pin) == GPIO_PIN_SET)
    {
        temp = 2; // KEY2按下
    }
  
    return temp;
}


uint8_t key_proc(void)
{
    key_val = key_read(); // 读取当前按键状态
    key_down = (key_val) & (key_val ^ key_old); // 检测按下事件
    key_up = (~key_val) & (key_val ^ key_old); // 检测抬起事件
    key_old = key_val; // 更新上一次按键状态

    return key_val; // 返回当前按键状态
}

uint8_t bsp_key1_level(void)
{
    return (uint8_t)HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin);
}

uint8_t bsp_key2_level(void)
{
    return (uint8_t)HAL_GPIO_ReadPin(KEY2_GPIO_Port, KEY2_Pin);
}

