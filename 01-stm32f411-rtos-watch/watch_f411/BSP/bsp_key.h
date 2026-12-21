#ifndef BSP_KEY_H
#define BSP_KEY_H

#include <stdint.h>

uint8_t key_read(void);
uint8_t key_proc(void);
uint8_t bsp_key1_level(void);
uint8_t bsp_key2_level(void);

#endif