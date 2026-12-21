#include "ebtn_app.h"
#include "app_lvgl.h"
#include "ebtn.h"
#include "main.h"


typedef enum
{
    KEY1 = 1,
    KEY2,
//    USER_BUTTON_2,
//    USER_BUTTON_3,
//    USER_BUTTON_4,
//    USER_BUTTON_5,
//    USER_BUTTON_6,
//    USER_BUTTON_7,
//    USER_BUTTON_8,
//    USER_BUTTON_9,
//    USER_BUTTON_MAX,

//    USER_BUTTON_COMBO_0 = 0x100,
//    USER_BUTTON_COMBO_1,
//    USER_BUTTON_COMBO_2,
//    USER_BUTTON_COMBO_3,
//    USER_BUTTON_COMBO_MAX,
} user_button_t;




/* User defined settings */

/* 2. 设置按键参数 */
static const ebtn_btn_param_t key_param =
    EBTN_PARAMS_INIT(
        20,     // 按下消抖
        20,     // 释放消抖
        30,     // 最短点击时间
        500,    // 最长点击时间
        250,    // 连击间隔
        100,    // 持续按下事件周期
        2       // 最大连击次数
    );

/* 3. 创建两个按键实例 */
static ebtn_btn_t keys[] =
{
    EBTN_BUTTON_INIT(KEY1, &key_param),
    EBTN_BUTTON_INIT(KEY2, &key_param)
};


//static ebtn_btn_t btns[] = {
//        EBTN_BUTTON_INIT(USER_BUTTON_0, &defaul_ebtn_param),
//        EBTN_BUTTON_INIT(USER_BUTTON_1, &defaul_ebtn_param),
//        EBTN_BUTTON_INIT(USER_BUTTON_2, &defaul_ebtn_param),
//        EBTN_BUTTON_INIT(USER_BUTTON_3, &defaul_ebtn_param),
//        EBTN_BUTTON_INIT(USER_BUTTON_4, &defaul_ebtn_param),
//        EBTN_BUTTON_INIT(USER_BUTTON_5, &defaul_ebtn_param),
//};


//static ebtn_btn_combo_t btns_combo[] = {
//        EBTN_BUTTON_COMBO_INIT(USER_BUTTON_COMBO_0, &defaul_ebtn_param),
//        EBTN_BUTTON_COMBO_INIT(USER_BUTTON_COMBO_1, &defaul_ebtn_param),
//};

/* 4. 读取按键状态的回调函数 */
static uint8_t key_get_state(ebtn_btn_t *btn)
{
    switch (btn->key_id)
    {
        case KEY1:
            return HAL_GPIO_ReadPin(
                GPIOA, GPIO_PIN_5) == GPIO_PIN_RESET;

        case KEY2:
            return HAL_GPIO_ReadPin(
                GPIOA, GPIO_PIN_4) == GPIO_PIN_SET;

        default:
            return 0;
    }
}

#define POWER_KEY_LONG_PRESS_MS 1000U
#define POWER_KEYS_STARTUP_RELEASE_MS 30U

static uint32_t s_release_started_ms;
static uint8_t s_release_timing;
static uint8_t s_power_keys_armed;

volatile uint32_t g_key2_short_press_count; // 仅记录通过 ebtn 消抖和短按时长检查的释放事件。

static void handle_key_release(ebtn_btn_t *btn)
{
  // 释放回调执行时，time_change 仍记录已消抖的按下时刻。
  uint32_t held_ms = HAL_GetTick() - btn->time_change;

  if (s_power_keys_armed == 0U)
  {
    return;
  }
  if ((btn->key_id == KEY1) && (held_ms >= POWER_KEY_LONG_PRESS_MS))
  {
    app_lvgl_shutdown();
    return;
  }

  if ((held_ms < btn->param->time_click_pressed_min) ||
      (held_ms > btn->param->time_click_pressed_max))
  {
    return;
  }

  if (btn->key_id == KEY1)
  {
    app_lvgl_return_home();
  }
  else if (btn->key_id == KEY2)
  {
    g_key2_short_press_count++;
    app_lvgl_toggle_screen();
  }
}

/* 5. 按键事件回调函数 */
static void key_event(ebtn_btn_t *btn, ebtn_evt_t evt)
{
    switch (evt)
    {
        case EBTN_EVT_ONPRESS:
            app_lvgl_note_activity();
            my_printf(&huart1, "KEY%d Press\r\n",
                      btn->key_id);
            break;

        case EBTN_EVT_ONRELEASE:
            handle_key_release(btn);
            my_printf(&huart1, "KEY%d Release\r\n",
                      btn->key_id);
            break;

        case EBTN_EVT_ONCLICK:
            if (btn->click_cnt == 1)
            {
                my_printf(&huart1, "KEY%d Single Click\r\n",
                          btn->key_id);
            }
            else if (btn->click_cnt == 2)
            {
                my_printf(&huart1, "KEY%d Double Click\r\n",
                          btn->key_id);
            }
            break;

        case EBTN_EVT_KEEPALIVE:
            if (btn->keepalive_cnt == 10)
            {
                my_printf(&huart1, "KEY%d Long Press\r\n",
                          btn->key_id);
            }
            break;

        default:
            break;
    }
}

/* 6. 初始化按键库 */
void key_init(void)
{
    ebtn_init(
        keys,
        EBTN_ARRAY_SIZE(keys),
        NULL,
        0,
        key_get_state,
        key_event
    );
}

void key_require_release(void)
{
  // 复用开机按键保护，先吃掉唤醒按键的松手。
  s_power_keys_armed = 0U;
  s_release_timing = 0U;
}

/* 7. 周期性扫描按键 */
void key_scan(void)
{
    uint32_t now_ms = HAL_GetTick();

    ebtn_process(now_ms);
    if (s_power_keys_armed == 0U)
    {
        // 启动时需要先观察到双键稳定松开，忽略开机按键的释放事件。
        if ((key_get_state(&keys[0]) != 0U) || (key_get_state(&keys[1]) != 0U))
        {
            s_release_timing = 0U;
        }
        else if (s_release_timing == 0U)
        {
            s_release_started_ms = now_ms;
            s_release_timing = 1U;
        }
        else if ((now_ms - s_release_started_ms) >= POWER_KEYS_STARTUP_RELEASE_MS)
        {
            s_power_keys_armed = 1U;
        }
    }
}


//ebtn_init(btns, EBTN_ARRAY_SIZE(btns), btns_combo, EBTN_ARRAY_SIZE(btns_combo),
//              prv_btn_get_state, prv_btn_event);


//ebtn_combo_btn_add_btn(&btns_combo[0], USER_BUTTON_0);
//ebtn_combo_btn_add_btn(&btns_combo[0], USER_BUTTON_1);

//ebtn_combo_btn_add_btn(&btns_combo[1], USER_BUTTON_2);
//ebtn_combo_btn_add_btn(&btns_combo[1], USER_BUTTON_3);


//// dynamic register
//for (int i = 0; i < (EBTN_ARRAY_SIZE(btns_dyn)); i++)
//{
//    ebtn_register(&btns_dyn[i]);
//}

//ebtn_combo_btn_add_btn(&btns_combo_dyn[0].btn, USER_BUTTON_4);
//ebtn_combo_btn_add_btn(&btns_combo_dyn[0].btn, USER_BUTTON_5);

//ebtn_combo_btn_add_btn(&btns_combo_dyn[1].btn, USER_BUTTON_6);
//ebtn_combo_btn_add_btn(&btns_combo_dyn[1].btn, USER_BUTTON_7);

//for (int i = 0; i < (EBTN_ARRAY_SIZE(btns_combo_dyn)); i++)
//{
//    ebtn_combo_register(&btns_combo_dyn[i]);
//}

