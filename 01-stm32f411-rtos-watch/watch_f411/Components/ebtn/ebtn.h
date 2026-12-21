#ifndef _EBTN_H
#define _EBTN_H

#include <stdint.h>
#include <string.h>

#include "bit_array.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

// #define EBTN_CONFIG_TIMER_16

// 如需节省内存，可以启用 EBTN_CONFIG_TIMER_16，使用 uint16_t 保存时间。
#ifdef EBTN_CONFIG_TIMER_16
typedef uint16_t ebtn_time_t;
typedef int16_t ebtn_time_sign_t;
#define MAX_TIME_VALUE (0xffff)
#else
typedef uint32_t ebtn_time_t;
typedef int32_t ebtn_time_sign_t;
#define MAX_TIME_VALUE (0xffffffff)
#endif

/* 结构体前向声明 */
struct ebtn_btn;
struct ebtn;

#define EBTN_MAX_KEYNUM (64)

/**
 * \brief           按键事件列表。
 */
typedef enum
{
    EBTN_EVT_ONPRESS = 0x00, /*!< 按下事件，消抖确认有效按下后发出。 */
    EBTN_EVT_ONRELEASE,      /*!< 释放事件，输入由有效转为无效并通过释放消抖后发出。 */
    EBTN_EVT_ONCLICK,        /*!< 点击事件，检测到符合配置的有效按下和释放序列后发出。 */
    EBTN_EVT_KEEPALIVE,      /*!< 持续按下事件，在按键保持按下时按周期发出。 */
} ebtn_evt_t;

#define EBTN_EVT_MASK_ONPRESS   (1 << EBTN_EVT_ONPRESS)
#define EBTN_EVT_MASK_ONRELEASE (1 << EBTN_EVT_ONRELEASE)
#define EBTN_EVT_MASK_ONCLICK   (1 << EBTN_EVT_ONCLICK)
#define EBTN_EVT_MASK_KEEPALIVE (1 << EBTN_EVT_KEEPALIVE)

#define EBTN_EVT_MASK_ALL (EBTN_EVT_MASK_ONPRESS | EBTN_EVT_MASK_ONRELEASE | EBTN_EVT_MASK_ONCLICK | EBTN_EVT_MASK_KEEPALIVE)

/**
 * @brief  计算两个绝对时刻的时间差。time1 小于 time2 时走回绕分支。
 * @param[in]  time1: 第一个绝对时刻，采用库内部时间单位
 * @param[in]  time2: 第二个绝对时刻，采用库内部时间单位
 * @return 有符号的相对时间差，单位与输入相同。
 */
static inline ebtn_time_sign_t ebtn_timer_sub(ebtn_time_t time1, ebtn_time_t time2)
{
    if(time1 >= time2)
    {
        return time1 - time2;
    }
    else
    {
        return MAX_TIME_VALUE - time2 + time1;
    }
    
}

// 可用下面的宏测试直接相减在计时器回绕处的问题。
// #define ebtn_timer_sub(time1, time2) (time1 - time2)

/**
 * \brief           按键事件回调函数类型。
 * \param[in]       btn: 触发事件的按键实例
 * \param[in]       evt: 事件类型
 */
typedef void (*ebtn_evt_fn)(struct ebtn_btn *btn, ebtn_evt_t evt);

/**
 * \brief           读取按键或输入状态的回调函数。
 *
 * \param[in]       btn: 要读取状态的按键实例
 * \return          按键按下时返回 1，释放时返回 0。
 */
typedef uint8_t (*ebtn_get_state_fn)(struct ebtn_btn *btn);

/**
 * \brief           按键参数结构体。
 */
typedef struct ebtn_btn_param
{
    /**
     * \brief           按下事件的最短消抖时间，单位为毫秒。
     *
     * 配置为正数时，输入必须持续处于有效状态至少这么久，才确认一次有效按下。
     *
     * \note            设为 0 时跳过按下消抖，检测到输入有效即可确认。此时应由外部电路或逻辑保证输入变化稳定。
     */
    uint16_t time_debounce; /*!< 按下消抖时间，单位为毫秒。 */

    /**
     * \brief           释放事件的最短消抖时间，单位为毫秒。
     *
     * 输入要持续处于释放状态至少这么久，才确认一次有效释放。
     * 这能避免短暂的信号变化被误判为释放。
     *
     * \note            设为 0 时跳过释放消抖，检测到输入无效即可确认有效释放。
     */
    uint16_t time_debounce_release; /*!< 释放消抖时间，单位为毫秒。 */

    /**
     * \brief           有效点击需要的最短按住时间，单位为毫秒。
     *
     * 按下经消抖确认后，至少保持这么久，释放时才可能计作有效点击。
     * 设为 0 时，取消最短时长限制。
     */
    uint16_t time_click_pressed_min; /*!< 有效点击的最短按住时间。 */

    /**
     * \brief           有效点击允许的最长按住时间，单位为毫秒。
     *
     * 超过此时长的按下不会计入普通点击。使用 -1 转换为 uint16_t 的最大值，可放宽此限制。
     */
    uint16_t time_click_pressed_max; /*!< 有效点击的最长按住时间。 */

    /**
     * \brief           两次点击仍可算作连击所允许的最大间隔，单位为毫秒。
     *
     * 间隔从上一次有效释放计到下一次有效按下。
     * 这个时间也作为待上报点击的等待期限。若超时仍无下一次有效按下，库报告已经累计的点击，并清空这一组的计数。
     */
    uint16_t time_click_multi_max; /*!< 判定为连续点击所允许的最大间隔。 */

    /**
     * \brief           持续按下事件的周期，单位为毫秒。
     *
     * 确认有效按下后，保持按下达到一个周期时才发送首次事件，随后按周期发送。
     */
    uint16_t time_keepalive_period; /*!< 持续按下事件的周期，单位为毫秒。 */

    /**
     * \brief           一组连击允许累计的最大次数。
     *
     * 达到上限时可在最后一次有效释放后立即报告。未达上限时，可以等连击间隔超时后报告，或在确认新的按下之前先报告已经结束的一组。
     */
    uint16_t max_consecutive; /*!< 允许的最大连击次数。 */
} ebtn_btn_param_t;

#define EBTN_PARAMS_INIT(_time_debounce, _time_debounce_release, _time_click_pressed_min, _time_click_pressed_max, _time_click_multi_max,                      \
                         _time_keepalive_period, _max_consecutive)                                                                                             \
    {                                                                                                                                                          \
        .time_debounce = _time_debounce, .time_debounce_release = _time_debounce_release, .time_click_pressed_min = _time_click_pressed_min,                   \
        .time_click_pressed_max = _time_click_pressed_max, .time_click_multi_max = _time_click_multi_max, .time_keepalive_period = _time_keepalive_period,     \
        .max_consecutive = _max_consecutive                                                                                                                    \
    }

#define EBTN_BUTTON_INIT_RAW(_key_id, _param, _mask)                                                                                                           \
    {                                                                                                                                                          \
        .key_id = _key_id, .param = _param, .event_mask = _mask,                                                                                               \
    }

#define EBTN_BUTTON_INIT(_key_id, _param) EBTN_BUTTON_INIT_RAW(_key_id, _param, EBTN_EVT_MASK_ALL)

#define EBTN_BUTTON_DYN_INIT(_key_id, _param)                                                                                                                  \
    {                                                                                                                                                          \
        .next = NULL, .btn = EBTN_BUTTON_INIT(_key_id, _param),                                                                                                \
    }

#define EBTN_BUTTON_COMBO_INIT_RAW(_key_id, _param, _mask)                                                                                                     \
    {                                                                                                                                                          \
        .comb_key = {0}, .btn = EBTN_BUTTON_INIT_RAW(_key_id, _param, _mask),                                                                                  \
    }

#define EBTN_BUTTON_COMBO_INIT(_key_id, _param)                                                                                                                \
    {                                                                                                                                                          \
        .comb_key = {0}, .btn = EBTN_BUTTON_INIT(_key_id, _param),                                                                                             \
    }

#define EBTN_BUTTON_COMBO_DYN_INIT(_key_id, _param)                                                                                                            \
    {                                                                                                                                                          \
        .next = NULL, .btn = EBTN_BUTTON_COMBO_INIT(_key_id, _param),                                                                                          \
    }

#define EBTN_ARRAY_SIZE(_arr) sizeof(_arr) / sizeof((_arr)[0])

/**
 * \brief           单个按键的状态结构体。
 */
typedef struct ebtn_btn
{
    uint16_t key_id;    /*!< 提供给回调使用的用户自定义参数。 */
    uint8_t flags;      /*!< 库内部使用的状态标志。 */
    uint8_t event_mask; /*!< 控制哪些按键事件会通知应用的掩码。 */

    ebtn_time_t time_change;       /*!< 上次消抖确认状态切换的时刻，单位为毫秒。 */
    ebtn_time_t time_state_change; /*!< 上次采样发现原始状态变化的时刻，单位为毫秒。 */

    ebtn_time_t keepalive_last_time; /*!< 上一次持续按下事件的计时时刻，单位为毫秒。 */
    ebtn_time_t click_last_time;     /*!< 上一次确认有效点击的时刻，单位为毫秒，确认和通知应用可能发生在不同时间。 */

    uint16_t keepalive_cnt; /*!< 确认有效按下后累计的持续按下事件次数，在下一次有效按下时清零。 */
    uint16_t click_cnt;     /*!< 满足最大间隔要求的连续点击次数。 */

    const ebtn_btn_param_t *param;
} ebtn_btn_t;

/**
 * \brief           组合按键结构体。
 */
typedef struct ebtn_btn_combo
{
    BIT_ARRAY_DEFINE(comb_key, EBTN_MAX_KEYNUM); /*!< 组合成员位图。1 表示选中该按键，0 表示未选中。 */

    ebtn_btn_t btn;
} ebtn_btn_combo_t;

/**
 * \brief           动态注册的普通按键结构体。
 */
typedef struct ebtn_btn_dyn
{
    struct ebtn_btn_dyn *next; /*!< 指向链表中的下一个普通按键。 */

    ebtn_btn_t btn;
} ebtn_btn_dyn_t;

/**
 * \brief           动态注册的组合按键结构体。
 */
typedef struct ebtn_btn_combo_dyn
{
    struct ebtn_btn_combo_dyn *next; /*!< 指向链表中的下一个组合按键。 */

    ebtn_btn_combo_t btn;
} ebtn_btn_combo_dyn_t;

/**
 * \brief           easy_button 按键组结构体。
 */
typedef struct ebtn
{
    ebtn_btn_t *btns;             /*!< 指向静态普通按键数组。 */
    uint16_t btns_cnt;            /*!< 静态普通按键的数量。 */
    ebtn_btn_combo_t *btns_combo; /*!< 指向静态组合按键数组。 */
    uint16_t btns_combo_cnt;      /*!< 静态组合按键的数量。 */

    ebtn_btn_dyn_t *btn_dyn_head;             /*!< 指向动态普通按键链表。 */
    ebtn_btn_combo_dyn_t *btn_combo_dyn_head; /*!< 指向动态组合按键链表。 */

    ebtn_evt_fn evt_fn;             /*!< 按键事件回调函数指针。 */
    ebtn_get_state_fn get_state_fn; /*!< 读取按键状态的回调函数指针。 */

    BIT_ARRAY_DEFINE(old_state, EBTN_MAX_KEYNUM); /*!< 上次采样的按键状态，1 表示按下，0 表示释放。 */
} ebtn_t;

/**
 * \brief           读取按键输入，并根据状态处理按键事件。
 *
 * \param[in]       mstime: 当前系统时间，单位为毫秒
 */
void ebtn_process(ebtn_time_t mstime);

/**
 * \brief           使用调用者传入的状态表处理按键事件。
 *
 * \param[in]       curr_state: 全部按键的当前输入状态
 * \param[in]       mstime: 当前系统时间，单位为毫秒
 */
void ebtn_process_with_curr_state(bit_array_t *curr_state, ebtn_time_t mstime);

/**
 * \brief           查询按键是否已确认按下。
 * 通过按下消抖后到有效释放之前，按键处于有效按下状态。
 *
 * \param[in]       btn: 要查询的按键实例
 * \return          有效按下时返回 1，否则返回 0。
 */
int ebtn_is_btn_active(const ebtn_btn_t *btn);

/**
 * \brief           查询指定按键是否还有需要处理的状态或事件。
 * 可用于低功耗判断。按键处理结束后，系统可结合其他条件判断是否进入深度睡眠。
 *
 * \param[in]       btn: 要查询的按键实例
 * \return          正在处理时返回 1，否则返回 0。
 */
int ebtn_is_btn_in_process(const ebtn_btn_t *btn);

/**
 * \brief           查询是否仍有任一按键需要处理。
 * 可用于低功耗判断。所有按键空闲后，系统可结合其他条件判断是否进入深度睡眠。
 *
 * \return          有按键仍在处理时返回 1，否则返回 0。
 */
int ebtn_is_in_process(void);

/**
 * \brief           初始化按键管理器。
 * \param[in]       btns: 普通按键数组
 * \param[in]       btns_cnt: 普通按键数量
 * \param[in]       btns_combo: 组合按键数组
 * \param[in]       btns_combo_cnt: 组合按键数量
 * \param[in]       get_state_fn: 按需读取按键状态的回调函数
 * \param[in]       evt_fn: 处理按键事件的回调函数
 *
 * \return          成功返回 1，失败返回 0。
 */
int ebtn_init(ebtn_btn_t *btns, uint16_t btns_cnt, ebtn_btn_combo_t *btns_combo, uint16_t btns_combo_cnt, ebtn_get_state_fn get_state_fn, ebtn_evt_fn evt_fn);

/**
 * @brief 注册一个动态普通按键。
 *
 * @param button 要注册的动态普通按键实例
 * \return          成功返回 1，失败返回 0。
 */
int ebtn_register(ebtn_btn_dyn_t *button);

/**
 * \brief           注册一个动态组合按键。
 * \param[in]       button: 要注册的动态组合按键实例
 *
 * \return          成功返回 1，失败返回 0。
 */
int ebtn_combo_register(ebtn_btn_combo_dyn_t *button);

/**
 * \brief           获取当前普通按键总数。
 *
 * \return          当前普通按键总数。
 */
int ebtn_get_total_btn_cnt(void);

/**
 * \brief           按 key_id 查找库内部的按键索引 key_idx。
 * \param[in]       key_id: 按键 ID
 *
 * \return          失败返回 -1，成功返回内部索引 key_idx。
 */
int ebtn_get_btn_index_by_key_id(uint16_t key_id);

/**
 * \brief           按 key_id 查找按键实例，支持静态和动态注册的普通按键。
 *
 * \param[in]       key_id: 按键 ID
 *
 * \return          失败返回 NULL，成功返回按键实例的指针。
 */
ebtn_btn_t *ebtn_get_btn_by_key_id(uint16_t key_id);

/**
 * \brief           获取普通按键实例的内部索引 key_idx。
 * \param[in]       btn: 普通按键实例
 *
 * \return          失败返回 -1，成功返回内部索引 key_idx。
 */
int ebtn_get_btn_index_by_btn(ebtn_btn_t *btn);

/**
 * \brief           获取动态普通按键的内部索引 key_idx。
 * \param[in]       btn: 动态普通按键实例
 *
 * \return          失败返回 -1，成功返回内部索引 key_idx。
 */
int ebtn_get_btn_index_by_btn_dyn(ebtn_btn_dyn_t *btn);

/**
 * \brief           按内部索引把普通按键加入组合。
 * \param[in]       btn: 组合按键实例
 * \param[in]       idx: 普通按键的内部索引 key_idx
 */
void ebtn_combo_btn_add_btn_by_idx(ebtn_btn_combo_t *btn, int idx);

/**
 * \brief           按内部索引从组合中移除普通按键。
 * \param[in]       btn: 组合按键实例
 * \param[in]       idx: 普通按键的内部索引 key_idx
 */
void ebtn_combo_btn_remove_btn_by_idx(ebtn_btn_combo_t *btn, int idx);

/**
 * \brief           按 key_id 把普通按键加入组合。该普通按键必须已注册。
 * \param[in]       btn: 组合按键实例
 * \param[in]       key_id: 普通按键的 ID
 */
void ebtn_combo_btn_add_btn(ebtn_btn_combo_t *btn, uint16_t key_id);

/**
 * \brief           按 key_id 从组合中移除普通按键。该普通按键必须已注册。
 * \param[in]       btn: 组合按键实例
 * \param[in]       key_id: 普通按键的 ID
 */
void ebtn_combo_btn_remove_btn(ebtn_btn_combo_t *btn, uint16_t key_id);

/**
 * \brief           读取指定按键的持续按下事件周期。
 * \param[in]       btn: 要查询的按键实例
 * \return          事件周期，单位为毫秒。
 */
#define ebtn_keepalive_get_period(btn) ((btn)->time_keepalive_period)

/**
 * \brief           获取上次有效按下以来实际累计的持续按下事件次数。
 * 该宏直接读取已累计的次数。释放后保留该值，直到下一次有效按下。
 * \param[in]       btn: 要查询的按键实例
 * \return          自上次有效按下以来累计的持续按下事件次数。
 */
#define ebtn_keepalive_get_count(btn) ((btn)->keepalive_cnt)

/**
 * \brief           把给定毫秒数换算成指定按键的持续按下周期数。
 *
 * 可以将结果与 \ref ebtn_keepalive_get_count 返回的实际累计次数对照。
 *
 * \note            结果按完整周期取整，使用时按键的周期必须大于 0。
 * \note            使用宏，便于编译器在周期为常量时优化。
 *
 * \param[in]       btn: 要查询的按键实例
 * \param[in]       ms_time: 要换算的时长，单位为毫秒
 * \return          对应的持续按下周期数。
 */
#define ebtn_keepalive_get_count_for_time(btn, ms_time) ((ms_time) / ebtn_keepalive_get_period(btn))

/**
 * \brief           读取按键的连续点击次数。
 * \param[in]       btn: 要查询的按键实例
 * \return          该按键的连续点击次数。
 */
#define ebtn_click_get_count(btn) ((btn)->click_cnt)

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* _EBTN_H */
