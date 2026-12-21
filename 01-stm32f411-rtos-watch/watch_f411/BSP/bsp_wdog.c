/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp_wdog.h"
#include "main.h"

#define WDOG_WDI_PORT GPIOB
#define WDOG_WDI_PIN GPIO_PIN_2

void bsp_wdog_connect(void)
{
  GPIO_InitTypeDef gpio = {0};

  // 先准备 WDI 高电平，进入试验后由第一轮翻转产生下降沿。
  HAL_GPIO_WritePin(WDOG_WDI_PORT, WDOG_WDI_PIN, GPIO_PIN_SET);
  gpio.Pin = WDOG_WDI_PIN;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(WDOG_WDI_PORT, &gpio);
  HAL_GPIO_WritePin(WDOG_BYPASS_GPIO_Port, WDOG_BYPASS_Pin, GPIO_PIN_RESET);
}

void bsp_wdog_toggle_wdi(void)
{
  HAL_GPIO_TogglePin(WDOG_WDI_PORT, WDOG_WDI_PIN);
}

void bsp_wdog_bypass(void)
{
  GPIO_InitTypeDef gpio = {0};

  // 先断开 NRST 通路，再把 WDI 还原为高阻。
  HAL_GPIO_WritePin(WDOG_BYPASS_GPIO_Port, WDOG_BYPASS_Pin, GPIO_PIN_SET);
  gpio.Pin = WDOG_WDI_PIN;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(WDOG_WDI_PORT, &gpio);
}

uint32_t bsp_wdog_take_reset_flags(void)
{
  uint32_t flags = RCC->CSR & (RCC_CSR_BORRSTF | RCC_CSR_PINRSTF | RCC_CSR_PORRSTF |
                               RCC_CSR_SFTRSTF | RCC_CSR_IWDGRSTF | RCC_CSR_WWDGRSTF |
                               RCC_CSR_LPWRRSTF);

  __HAL_RCC_CLEAR_RESET_FLAGS();
  return flags;
}
