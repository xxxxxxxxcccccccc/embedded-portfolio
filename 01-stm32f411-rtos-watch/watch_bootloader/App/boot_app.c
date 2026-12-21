/* SPDX-License-Identifier: GPL-3.0-only */
#include "boot_app.h"
#include "bsp_upgrade.h"
#include "main.h"
#include "usart.h"

#define SRAM_END_EXCLUSIVE 0x20020000UL
#define THUMB_BIT 1UL
#define STACK_ALIGNMENT 8UL
#define VECTOR_WORDS_BYTES 8UL

typedef enum
{
  BOOT_STAGE_INIT,
  BOOT_STAGE_KEY1_HOLD,
  BOOT_STAGE_BAD_VECTOR,
  BOOT_STAGE_BAD_CLOCK,
  BOOT_STAGE_JUMP,
  BOOT_STAGE_UART_CLEANUP_FAILED,
  BOOT_STAGE_BAD_IMAGE
} boot_stage_t;

volatile boot_stage_t g_boot_stage;
volatile uint32_t g_boot_app_msp;
volatile uint32_t g_boot_app_reset;

__NO_RETURN void boot_jump_to_app(uint32_t msp, uint32_t reset_vector);

uint8_t boot_app_vectors_valid(uint32_t image_bytes)
{
  const volatile uint32_t *vectors = (const volatile uint32_t *)UPGRADE_APP_BASE;
  uint32_t msp = vectors[0];
  uint32_t reset_vector = vectors[1];
  uint32_t entry = reset_vector & ~THUMB_BIT;

  // 栈顶允许等于 SRAM 上界，第一次入栈向低地址增长。
  return (image_bytes >= VECTOR_WORDS_BYTES + 2U) && (image_bytes <= UPGRADE_APP_MAX_BYTES) &&
         (msp > SRAM_BASE) && (msp <= SRAM_END_EXCLUSIVE) &&
         ((msp & (STACK_ALIGNMENT - 1UL)) == 0UL) &&
         ((reset_vector & THUMB_BIT) != 0UL) &&
         (entry >= UPGRADE_APP_BASE + VECTOR_WORDS_BYTES) &&
         (entry <= UPGRADE_APP_BASE + image_bytes - 2U);
}

static void boot_prepare_interrupts(void)
{
  uint32_t group;
  uint32_t groups = (SCnSCB->ICTR & SCnSCB_ICTR_INTLINESNUM_Msk) + 1U;

  __disable_irq();
  SysTick->CTRL = 0U;
  SysTick->LOAD = 0U;
  SysTick->VAL = 0U;
  for (group = 0U; group < groups; group++)
  {
    NVIC->ICER[group] = 0xFFFFFFFFUL;
    NVIC->ICPR[group] = 0xFFFFFFFFUL;
  }
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
  SCB->VTOR = UPGRADE_APP_BASE;
  __DSB();
  __ISB();
}

void boot_app_try_start(void)
{
  const volatile uint32_t *vectors = (const volatile uint32_t *)UPGRADE_APP_BASE;
  uint32_t msp = vectors[0];
  uint32_t reset_vector = vectors[1];
  uint32_t image_bytes;

  g_boot_app_msp = msp;
  g_boot_app_reset = reset_vector;
  // 等按键电平稳定，手动恢复分支优先。
  HAL_Delay(20U);
  if (HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) == GPIO_PIN_RESET)
  {
    g_boot_stage = BOOT_STAGE_KEY1_HOLD;
    return;
  }
  image_bytes = bsp_upgrade_image_bytes();
  if (image_bytes == 0U)
  {
    g_boot_stage = BOOT_STAGE_BAD_IMAGE;
    return;
  }
  if (boot_app_vectors_valid(image_bytes) == 0U)
  {
    g_boot_stage = BOOT_STAGE_BAD_VECTOR;
    return;
  }
  if (bsp_upgrade_can_boot() == 0U)
  {
    g_boot_stage = BOOT_STAGE_BAD_IMAGE;
    return;
  }
  if (__HAL_RCC_GET_SYSCLK_SOURCE() != RCC_SYSCLKSOURCE_STATUS_HSI)
  {
    g_boot_stage = BOOT_STAGE_BAD_CLOCK;
    return;
  }

  // CubeMX 在选择分支前初始化 USART1，正常启动时先交还给 APP。
  if (HAL_UART_DeInit(&huart1) != HAL_OK)
  {
    g_boot_stage = BOOT_STAGE_UART_CLEANUP_FAILED;
    return;
  }

  g_boot_stage = BOOT_STAGE_JUMP;
  boot_prepare_interrupts();
  boot_jump_to_app(msp, reset_vector);
}
