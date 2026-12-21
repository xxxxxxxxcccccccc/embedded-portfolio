#ifndef WATCH_APP_PULSE_H
#define WATCH_APP_PULSE_H

#include <stdint.h>

// 门控和插值使用相同的有效间隔上限。
#define APP_PULSE_MAX_GAP_MS 125U

typedef enum
{
  APP_PULSE_DIAG_NONE = 0,
  APP_PULSE_DIAG_OK = 1,
  APP_PULSE_DIAG_WINDOW_SHORT = 2,
  APP_PULSE_DIAG_LOW_ENERGY = 3,
  APP_PULSE_DIAG_LOW_SCORE = 4,
  APP_PULSE_DIAG_NO_CROSSING = 5,
  APP_PULSE_DIAG_MISMATCH = 6,
  APP_PULSE_DIAG_FLAT_RECENT = 7,
  APP_PULSE_DIAG_GATE_RESET = 8,
  APP_PULSE_DIAG_GAP_RESET = 9,
  APP_PULSE_DIAG_OPT_READ_ERR = 10,
  APP_PULSE_DIAG_ACC_READ_ERR = 11
} app_pulse_diag_reason_t;

typedef struct
{
  uint32_t tick;
  uint16_t seq;
  uint16_t ac_p2p;
  uint16_t ac_rms_x10;
  uint16_t score_x1000;
  uint8_t reason;
  uint8_t points;
  uint8_t cross_bpm;
  uint8_t win_bpm;
  uint8_t corr_bpm;
  uint8_t out_bpm;
} app_pulse_diag_t;

// 仅传感器任务调用。输出为静止光学周期估计，0 表示尚无可信读数。
void app_pulse_reset(void);
uint8_t app_pulse_sample(uint32_t now_ms, uint16_t raw);
void app_pulse_diag_get(app_pulse_diag_t *diag);
void app_pulse_diag_note_event(uint32_t now_ms, app_pulse_diag_reason_t reason);
void app_pulse_diag_note_settling(uint32_t now_ms);

#endif
