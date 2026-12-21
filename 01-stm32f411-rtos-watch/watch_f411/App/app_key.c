#include "app_key.h"
#include "bsp_key.h"
#include <stdint.h>

volatile uint32_t g_key1_level;
volatile uint32_t g_key2_level;


void app_key_init(void)
{
    app_key_step();
}

void app_key_step(void)
{
    g_key1_level = bsp_key1_level();
    g_key2_level = bsp_key2_level();
}

