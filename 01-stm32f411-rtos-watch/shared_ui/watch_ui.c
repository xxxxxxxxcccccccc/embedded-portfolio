#include "watch_ui.h"
#include "watch_ui_assets.h"
#include "lvgl.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

#define INK 0xF5F5F7U
#define MUTED 0x98989DU
#define CARD 0x1C1C1EU
#define BORDER 0x2C2C2EU
#define RED 0xFF375FU
#define ROSE 0xFA114FU
#define GREEN 0x30D158U
#define BLUE 0x0A84FFU
#define ORANGE 0xFF9F0AU
#define VIOLET 0xAF52DEU
#define FOCUS_MS 1500000U
#define STEP_GOAL 8000U
#define CHART_POINTS 24U

typedef enum
{
  FACE, STACK, CONTROL, HEART, ACTIVITY, APPS, COMPASS, MAG, ENV, STOPWATCH, FOCUS, SYSTEM,
  POWER, BLUETOOTH, UPGRADE, PAGE_COUNT
} page_t;

static lv_obj_t *s_track;
static lv_obj_t *s_tiles[APPS];
static lv_obj_t *s_tile_clock[APPS];
static lv_obj_t *s_panel;
static lv_obj_t *s_panel_clock;
static lv_obj_t *s_list;
static lv_obj_t *s_date;
static lv_obj_t *s_dock_power;
static lv_obj_t *s_battery_arc;
static lv_obj_t *s_control_pill;
static lv_obj_t *s_control_percent;
static lv_obj_t *s_control_voltage;
static lv_obj_t *s_idle_label;
static lv_obj_t *s_wrist_button;
static lv_obj_t *s_dnd_button;
static lv_obj_t *s_stack_env;
static lv_obj_t *s_stack_heading;
static lv_obj_t *s_steps_label;
static lv_obj_t *s_step_percent;
static lv_obj_t *s_steps_arc;
static lv_obj_t *s_chart;
static lv_obj_t *s_optical_status;
static lv_obj_t *s_face_optical;
static lv_obj_t *s_face_bpm;
static lv_obj_t *s_face_heart;
static bool s_measure_paused;
static bool s_pulse_held;
static uint32_t s_last_valid_ms;
static lv_obj_t *s_stack_bpm;
static lv_obj_t *s_heart_bpm;
static lv_obj_t *s_recent_bpm;
static lv_obj_t *s_bpm_range;
static lv_obj_t *s_kcal;
static lv_obj_t *s_distance;
static uint32_t s_bpm_day;
static uint8_t s_bpm;
static uint8_t s_bpm_low;
static uint8_t s_bpm_high;
static uint8_t s_bpm_recent;
static bool s_low_battery;
static lv_obj_t *s_notice;
static uint32_t s_notice_ms;
static lv_chart_series_t *s_series;
static lv_obj_t *s_values[6];
static int16_t s_mag[3];
static bool s_mag_valid;
static lv_obj_t *s_bars[3];
static lv_obj_t *s_dial;
static lv_obj_t *s_target_arc;
static lv_obj_t *s_timer_primary;
static lv_obj_t *s_timer_secondary;
static lv_obj_t *s_torch;
static page_t s_detail;
static page_t s_launcher_back;
static page_t s_detail_back;
static page_t s_compass_back;
static page_t s_system_back;
static bool s_upgrade_enabled;
static page_t s_tile_back;
static lv_coord_t s_list_scroll;
static lv_point_t s_edge_start;
static bool s_edge;
static bool s_wrist = true;
static bool s_dnd;
static uint8_t s_percent = UINT8_MAX;
static uint16_t s_battery_mv;
static uint8_t s_hour = UINT8_MAX;
static uint8_t s_minute = UINT8_MAX;
static uint8_t s_second = UINT8_MAX;
static uint8_t s_month;
static uint8_t s_day;
static uint8_t s_weekday;
static uint32_t s_steps = UINT32_MAX;
static uint32_t s_rx;
static uint16_t s_raw;
static uint8_t s_gate;
static uint16_t s_heading = UINT16_MAX;
static uint16_t s_target = UINT16_MAX;
static watch_ui_compass_state_t s_compass_state;
static bool s_env_valid;
static bool s_pressure_valid;
static int16_t s_temp;
static uint16_t s_rh;
static uint32_t s_pressure;
static uint32_t s_stopped_time;
static uint32_t s_sw_start;
static uint32_t s_sw_elapsed;
static bool s_sw_running;
static uint32_t s_lap;
static uint32_t s_lap_count;
static uint32_t s_focus_start;
static uint32_t s_focus_left = FOCUS_MS;
static bool s_focus_running;
static uint32_t s_shown = UINT32_MAX;
static watch_ui_action_cb_t s_action;

static void open_page(page_t page, page_t back);

uint8_t watch_ui_bluetooth_is_open(void)
{
  return s_panel != NULL && s_detail == BLUETOOTH;
}

void watch_ui_time_sync_result(uint8_t success)
{
  if (watch_ui_bluetooth_is_open())
  {
    lv_label_set_text(s_values[1], success ? "已校时" : "请重新校时");
    lv_obj_set_style_text_color(s_values[1], lv_color_hex(success ? GREEN : ORANGE), 0);
  }
}

static void refresh_sync_clock(void)
{
  if (!watch_ui_bluetooth_is_open()) return;
  if (s_hour == UINT8_MAX)
  {
    lv_label_set_text(s_values[2], "--:--:--");
    return;
  }
  lv_label_set_text_fmt(s_values[2], "%02u:%02u:%02u", (unsigned)s_hour,
                        (unsigned)s_minute, (unsigned)s_second);
}

static void refresh_environment(void);
static void refresh_power(void);
static void refresh_bearing(void);

static lv_obj_t *box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, lv_coord_t radius, uint32_t color)
{
  lv_obj_t *obj = lv_obj_create(parent);

  lv_obj_remove_style_all(obj);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_size(obj, w, h);
  lv_obj_set_style_radius(obj, radius, 0);
  lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
  return obj;
}

static lv_obj_t *text(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                      const lv_font_t *font, uint32_t color, const char *value)
{
  lv_obj_t *obj = lv_label_create(parent);

  lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_set_style_text_font(obj, font, 0);
  lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
  lv_label_set_text(obj, value);
  lv_obj_set_pos(obj, x, y);
  return obj;
}

static lv_obj_t *card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                      lv_coord_t w, lv_coord_t h, lv_coord_t radius)
{
  lv_obj_t *obj = box(parent, x, y, w, h, radius, CARD);

  lv_obj_set_style_border_color(obj, lv_color_hex(BORDER), 0);
  lv_obj_set_style_border_width(obj, 1, 0);
  return obj;
}

static void center_line(lv_obj_t *obj, lv_coord_t width, lv_coord_t y)
{
  lv_obj_set_width(obj, width);
  lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(obj, LV_ALIGN_TOP_MID, 0, y);
}

static void tap(lv_obj_t *obj, lv_event_cb_t callback, uintptr_t value)
{
  lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, (void *)value);
}

static void image_at(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const lv_img_dsc_t *src)
{
  lv_obj_t *obj = lv_img_create(parent);

  lv_img_set_src(obj, src);
  lv_obj_set_pos(obj, x, y);
}

static lv_obj_t *ring(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t size,
                       lv_coord_t width, uint32_t track, uint32_t color)
{
  lv_obj_t *arc = lv_arc_create(parent);

  lv_obj_remove_style_all(arc);
  lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(arc, x, y);
  lv_obj_set_size(arc, size, size);
  lv_arc_set_rotation(arc, 270);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_range(arc, 0, 100);
  lv_arc_set_value(arc, 0);
  lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, lv_color_hex(track), LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  return arc;
}

static page_t active_tile(void)
{
  lv_obj_t *active = lv_tileview_get_tile_act(s_track);
  uint8_t i;

  for (i = 0; i < APPS; i++)
  {
    if (s_tiles[i] == active)
    {
      return (page_t)i;
    }
  }
  return FACE;
}

static void show_tile(page_t page)
{
  lv_obj_update_layout(s_track);
  lv_obj_set_tile(s_track, s_tiles[page], LV_ANIM_OFF);
}

static void tile_changed(lv_event_t *event)
{
  (void)event;
  if (active_tile() == FACE)
  {
    s_tile_back = FACE;
  }
}

static void back(void)
{
  page_t target;

  if (s_panel == NULL)
  {
    const page_t page = active_tile();

    open_page(page == HEART || page == ACTIVITY ? s_tile_back : FACE, FACE);
    return;
  }
  target = s_detail_back;
  if (s_detail == APPS)
  {
    s_list_scroll = 0;
    target = s_launcher_back;
  }
  if (s_detail == UPGRADE)
  {
    open_page(SYSTEM, s_system_back);
    return;
  }
  open_page(target, target == COMPASS ? s_compass_back : FACE);
}

static void back_tap(lv_event_t *event)
{
  (void)event;
  back();
}

static void edge(lv_event_t *event)
{
  lv_event_code_t code = lv_event_get_code(event);
  lv_indev_t *input = lv_indev_get_act();
  lv_point_t point;

  if (input == NULL)
  {
    return;
  }
  lv_indev_get_point(input, &point);
  if (code == LV_EVENT_PRESSED)
  {
    s_edge_start = point;
    s_edge = point.x <= 28;
  }
  else if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_RELEASED)
  {
    s_edge = false;
  }
  else if (code == LV_EVENT_PRESSING && s_edge)
  {
    int dx = point.x - s_edge_start.x;
    int dy = point.y - s_edge_start.y;

    if (dy <= -42 || dy >= 42)
    {
      s_edge = false;
    }
    else if (dx >= 48)
    {
      s_edge = false;
      lv_indev_wait_release(input);
      back();
    }
  }
}

static void show(lv_event_t *event)
{
  page_t page = (page_t)(uintptr_t)lv_event_get_user_data(event);
  page_t previous = s_panel == NULL ? active_tile() : s_detail;

  if (page == APPS)
  {
    s_list_scroll = 0;
    s_launcher_back = previous;
  }
  if (page == MAG && previous == COMPASS)
  {
    s_compass_back = s_detail_back;
  }
  if (page == UPGRADE) s_system_back = s_detail_back;
  open_page(page, previous);
}

static void show_clock(lv_obj_t *label)
{
  if (label == NULL)
  {
    return;
  }
  if (s_hour == UINT8_MAX)
  {
    lv_label_set_text(label, "--:--");
  }
  else
  {
    lv_label_set_text_fmt(label, "%02u:%02u", (unsigned)s_hour, (unsigned)s_minute);
  }
}

static lv_obj_t *topbar(lv_obj_t *parent, const char *title, uint32_t color)
{
  lv_obj_t *button = card(parent, 12, 8, 28, 28, 14);
  lv_obj_t *clock;

  lv_obj_center(text(button, 0, 0, &g_watch_font_ui_13, INK, "‹"));
  tap(button, back_tap, 0);
  text(parent, 48, 13, &g_watch_font_ui_13, color, title);
  clock = text(parent, 0, 0, &g_watch_font_ui_13, INK, "");
  show_clock(clock);
  lv_obj_align(clock, LV_ALIGN_TOP_RIGHT, -14, 12);
  return clock;
}

static void draw_dots(lv_event_t *event)
{
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
  lv_draw_rect_dsc_t style;
  lv_area_t area;
  uint8_t i;

  lv_obj_get_coords(lv_event_get_target(event), &area);
  lv_draw_rect_dsc_init(&style);
  style.bg_opa = LV_OPA_COVER;
  style.bg_color = lv_color_hex(0xC9B6FF);
  style.radius = 3;
  for (i = 0; i < 4; i++)
  {
    lv_coord_t x = area.x1 + 12 + 10 * (i % 2U);
    lv_coord_t y = area.y1 + 12 + 10 * (i / 2U);
    lv_area_t dot = {x, y, x + 5, y + 5};
    lv_draw_rect(ctx, &style, &dot);
  }
}

static void build_face(lv_obj_t *page)
{
  lv_obj_t *obj;

  image_at(page, 0, WATCH_UI_COVER_Y, &g_watch_img_night_cover);
  s_date = text(page, 0, 0, &g_watch_font_ui_13, 0xE8E2FF, "✦ 日期 --");
  center_line(s_date, 240, 10);
  s_tile_clock[FACE] = text(page, 0, 0, &g_watch_font_clock_58, 0xFFFFFF, "--:--");
  center_line(s_tile_clock[FACE], 240, 20);
  image_at(page, WATCH_UI_FG_X, WATCH_UI_FG_Y, &g_watch_img_night_depth);
  obj = box(page, 24, 224, 42, 42, 21, 0x141416);
  s_face_optical = ring(obj, 1, 1, 40, 4, 0x2C2C2E, RED);
  lv_arc_set_rotation(s_face_optical, 180);
  lv_arc_set_bg_angles(s_face_optical, 0, 270);
  lv_obj_set_style_arc_rounded(s_face_optical, true, LV_PART_MAIN);
  s_face_heart = text(obj, 0, 0, &g_watch_font_ui_13, RED, "♥");
  center_line(s_face_heart, 42, 5);
  s_face_bpm = text(obj, 0, 0, &g_watch_font_ui_13, INK, "--");
  center_line(s_face_bpm, 42, 18);
  tap(obj, show, HEART);
  obj = box(page, 99, 224, 42, 42, 21, 0x24193E);
  lv_obj_set_style_border_width(obj, 2, 0);
  lv_obj_set_style_border_color(obj, lv_color_hex(0x8E5BFF), 0);
  lv_obj_add_event_cb(obj, draw_dots, LV_EVENT_DRAW_MAIN_END, NULL);
  tap(obj, show, APPS);
  obj = box(page, 174, 224, 42, 42, 21, 0x141416);
  s_battery_arc = ring(obj, 1, 1, 40, 4, 0x2C2C2E, GREEN);
  lv_arc_set_rotation(s_battery_arc, 180);
  lv_arc_set_bg_angles(s_battery_arc, 0, 270);
  lv_obj_set_style_arc_rounded(s_battery_arc, true, LV_PART_MAIN);
  s_dock_power = text(obj, 0, 0, &g_watch_font_ui_13, GREEN, "--%");
  center_line(s_dock_power, 42, 12);
  tap(obj, show, SYSTEM);
}

static void build_stack(lv_obj_t *page)
{
  static const char *const titles[] = {"光学心率 · EM7028", "环境气象 · AHT21", "指南针 · LSM303"};
  static const uint32_t colors[] = {RED, BLUE, ORANGE};
  static const page_t pages[] = {HEART, ENV, COMPASS};
  uint8_t i;
  lv_obj_t *values[3];

  s_tile_clock[STACK] = topbar(page, "智能叠放", INK);
  for (i = 0; i < 3; i++)
  {
    lv_obj_t *obj = card(page, 12, 44 + i * 78, 216, 68, 18);

    box(obj, 12, 14, 4, 40, 2, colors[i]);
    text(obj, 26, 10, &g_watch_font_ui_13, colors[i], titles[i]);
    values[i] = text(obj, 26, 33, &g_watch_font_ui_13, INK, "--");
    tap(obj, show, pages[i]);
  }
  s_stack_bpm = values[0];
  lv_label_set_text(s_stack_bpm, "-- BPM · 等待采样");
  s_stack_env = values[1];
  s_stack_heading = values[2];
}

static void close_torch(lv_event_t *event)
{
  (void)event;
  lv_obj_add_flag(s_torch, LV_OBJ_FLAG_HIDDEN);
}

static void control_tap(lv_event_t *event)
{
  const uintptr_t index = (uintptr_t)lv_event_get_user_data(event);

  switch (index)
  {
    case 0:
      open_page(BLUETOOTH, CONTROL);
      break;
    case 1:
      open_page(SYSTEM, CONTROL);
      break;
    case 2:
      s_dnd = !s_dnd;
      if (s_action != NULL)
      {
        s_action(s_dnd ? WATCH_UI_ACTION_QUIET_ON : WATCH_UI_ACTION_QUIET_OFF);
      }
      lv_obj_set_style_bg_color(s_dnd_button, lv_color_hex(s_dnd ? 0x3B2362 : CARD), 0);
      lv_label_set_text(s_control_pill, s_dnd ? "勿扰已开启" : "勿扰已关闭");
      break;
    case 3:
      s_wrist = !s_wrist;
      lv_obj_set_style_bg_color(s_wrist_button, lv_color_hex(s_wrist ? GREEN : CARD), 0);
      lv_label_set_text(s_control_pill, s_dnd ? "勿扰中 · 抬腕暂停" : (s_wrist ? "抬腕已开启" : "抬腕已关闭"));
      if (s_action != NULL)
      {
        s_action(s_wrist ? WATCH_UI_ACTION_WRIST_ON : WATCH_UI_ACTION_WRIST_OFF);
      }
      break;
    case 4:
      lv_obj_clear_flag(s_torch, LV_OBJ_FLAG_HIDDEN);
      lv_obj_move_foreground(s_torch);
      break;
    case 5:
      open_page(POWER, CONTROL);
      break;
    case 6:
      if (s_action != NULL) s_action(WATCH_UI_ACTION_CHANGE_TIMEOUT);
      break;
    default:
      break;
  }
}

static void draw_control(lv_event_t *event)
{
  static const int8_t paths[6][10][4] = {
    {{5,6,17,17},{17,17,11,22},{11,22,11,2},{11,2,17,7},{17,7,5,18}},
    {{0,0,0,0}},
    {{10,4,6,6},{6,6,4,10},{4,10,5,16},{5,16,9,19},{9,19,15,19},{15,19,19,15},
     {19,15,14,14},{14,14,10,11},{10,11,9,7},{9,7,10,4}},
    {{8,3,15,3},{8,21,15,21},{7,6,16,6},{16,6,18,12},{18,12,15,18},{15,18,8,18},
     {8,18,5,12},{5,12,7,6},{11,8,11,12},{11,12,14,14}},
    {{12,2,12,5},{12,19,12,22},{2,12,5,12},{19,12,22,12},{5,5,7,7},{17,17,19,19},
     {5,19,7,17},{17,7,19,5}},
    {{12,2,12,11},{7,5,4,8},{4,8,3,13},{3,13,5,18},{5,18,10,21},{10,21,14,21},
     {14,21,19,18},{19,18,21,13},{21,13,20,8},{20,8,17,5}}
  };
  static const uint32_t colors[] = {INK, GREEN, 0xC9B6FF, 0x05210E, 0xFFD60A, RED};
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
  lv_draw_line_dsc_t style;
  lv_area_t area;
  uint8_t index = (uint8_t)(uintptr_t)lv_event_get_user_data(event);
  uint8_t i;

  lv_obj_get_coords(lv_event_get_target(event), &area);
  lv_draw_line_dsc_init(&style);
  style.width = 2;
  style.round_start = 1U;
  style.round_end = 1U;
  style.color = lv_color_hex(index == 3 && !s_wrist ? INK : colors[index]);
  area.x1 += 21;
  area.y1 += 11;
  for (i = 0; i < 10; i++)
  {
    const int8_t *p = paths[index][i];

    if (p[0] != p[2] || p[1] != p[3])
    {
      lv_point_t a = {area.x1 + p[0], area.y1 + p[1]};
      lv_point_t b = {area.x1 + p[2], area.y1 + p[3]};
      lv_draw_line(ctx, &style, &a, &b);
    }
  }
  if (index == 4)
  {
    lv_draw_arc_dsc_t sun;
    lv_point_t center = {area.x1 + 12, area.y1 + 12};

    lv_draw_arc_dsc_init(&sun);
    sun.color = style.color;
    sun.width = 2;
    lv_draw_arc(ctx, &sun, &center, 5, 0, 360);
  }
}

static void build_control(lv_obj_t *page)
{
  static const uint32_t colors[] = {BLUE, CARD, CARD, GREEN, CARD, CARD};
  lv_obj_t *obj;
  uint8_t i;

  obj = card(page, 45, 10, 150, 24, 12);
  s_control_pill = text(obj, 0, 0, &g_watch_font_ui_13, INK, "蓝牙 RX 0");
  center_line(s_control_pill, 146, 2);
  for (i = 0; i < 6; i++)
  {
    obj = card(page, 12 + 75 * (i % 3U), 48 + 56 * (i / 3U), 66, 46, 23);
    lv_obj_set_style_bg_color(obj, lv_color_hex(colors[i]), 0);
    if (i == 0 || i == 3)
    {
      lv_obj_set_style_border_width(obj, 0, 0);
    }
    tap(obj, control_tap, i);
    lv_obj_add_event_cb(obj, draw_control, LV_EVENT_DRAW_MAIN_END, (void *)(uintptr_t)i);
    if (i == 1)
    {
      s_control_percent = text(obj, 0, 0, &g_watch_font_ui_13, GREEN, "--%");
      center_line(s_control_percent, 62, 12);
    }
    else if (i == 2)
    {
      s_dnd_button = obj;
    }
    else if (i == 3)
    {
      s_wrist_button = obj;
    }
  }
  obj = card(page, 12, 168, 216, 44, 18);
  text(obj, 14, 13, &g_watch_font_ui_13, INK, "自动息屏");
  s_idle_label = text(obj, 0, 0, &g_watch_font_ui_13, BLUE, "30 秒  >");
  lv_obj_align(s_idle_label, LV_ALIGN_RIGHT_MID, -15, 0);
  tap(obj, control_tap, 6);
  obj = card(page, 12, 222, 216, 38, 16);
  s_control_voltage = text(obj, 0, 0, &g_watch_font_ui_13, GREEN, "PA1 电池 --");
  center_line(s_control_voltage, 210, 9);
}

void watch_ui_set_idle_seconds(uint8_t seconds)
{
  if (s_idle_label != NULL) lv_label_set_text_fmt(s_idle_label, "%u 秒  >", (unsigned)seconds);
}

void watch_ui_restore_preferences(uint8_t wrist, uint8_t quiet)
{
  s_wrist = wrist != 0U;
  s_dnd = quiet != 0U;
  lv_obj_set_style_bg_color(s_wrist_button, lv_color_hex(s_wrist ? GREEN : CARD), 0);
  lv_obj_set_style_bg_color(s_dnd_button, lv_color_hex(s_dnd ? 0x3B2362 : CARD), 0);
  if (s_dnd) lv_label_set_text(s_control_pill, "勿扰已开启");
  else lv_label_set_text(s_control_pill, s_wrist ? "抬腕已开启" : "抬腕已关闭");
}

static void build_heart(lv_obj_t *page)
{
  lv_obj_t *obj;

  s_tile_clock[HEART] = topbar(page, "心率", RED);
  s_heart_bpm = text(page, 16, 34, &g_watch_font_timer_38, INK, "--");
  text(page, 99, 53, &g_watch_font_ui_13, RED, "BPM · 估算");
  s_optical_status = text(page, 14, 76, &g_watch_font_ui_13, MUTED, "等待采样");
  obj = card(page, 12, 94, 216, 106, 16);
  lv_obj_set_style_bg_color(obj, lv_color_hex(0x14080B), 0);
  lv_obj_set_style_border_color(obj, lv_color_hex(0x3A1620), 0);
  s_chart = lv_chart_create(obj);
  lv_obj_set_pos(s_chart, 5, 5);
  lv_obj_set_size(s_chart, 204, 94);
  lv_obj_clear_flag(s_chart, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_opa(s_chart, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(s_chart, 0, 0);
  lv_obj_set_style_pad_all(s_chart, 1, 0);
  lv_obj_set_style_size(s_chart, 0, LV_PART_INDICATOR);
  lv_obj_set_style_line_width(s_chart, 2, LV_PART_ITEMS);
  lv_obj_set_style_line_color(s_chart, lv_color_hex(0x3A1620), LV_PART_MAIN);
  lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(s_chart, CHART_POINTS);
  lv_chart_set_update_mode(s_chart, LV_CHART_UPDATE_MODE_SHIFT);
  lv_chart_set_div_line_count(s_chart, 3, 4);
  lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
  s_series = lv_chart_add_series(s_chart, lv_color_hex(RED), LV_CHART_AXIS_PRIMARY_Y);
  obj = card(page, 12, 212, 104, 52, 14);
  text(obj, 11, 7, &g_watch_font_ui_13, MUTED, "最近有效");
  s_recent_bpm = text(obj, 11, 25, &g_watch_font_ui_13, INK, "-- BPM");
  obj = card(page, 124, 212, 104, 52, 14);
  text(obj, 11, 7, &g_watch_font_ui_13, MUTED, "本次区间");
  s_bpm_range = text(obj, 11, 25, &g_watch_font_ui_13, INK, "--");
}

static void build_activity(lv_obj_t *page)
{
  lv_obj_t *obj;

  s_tile_clock[ACTIVITY] = topbar(page, "活动", ROSE);
  s_steps_arc = ring(page, 52, 46, 136, 14, 0x36101B, ROSE);
  s_steps_label = text(page, 0, 0, &g_watch_font_num_22, INK, "--");
  center_line(s_steps_label, 130, 92);
  s_step_percent = text(page, 0, 0, &g_watch_font_ui_13, ROSE, "-- 目标");
  center_line(s_step_percent, 130, 123);
  obj = card(page, 12, 200, 104, 64, 16);
  text(obj, 11, 8, &g_watch_font_ui_13, MUTED, "热量估算");
  s_kcal = text(obj, 11, 34, &g_watch_font_ui_13, ROSE, "-- kcal");
  obj = card(page, 124, 200, 104, 64, 16);
  text(obj, 11, 8, &g_watch_font_ui_13, MUTED, "距离估算");
  s_distance = text(obj, 11, 34, &g_watch_font_ui_13, INK, "-- km");
}

static void build_apps(void)
{
  static const page_t destinations[] = {HEART, ACTIVITY, COMPASS, ENV, MAG, STOPWATCH, FOCUS, SYSTEM};
  static const char *const names[] = {"光学心率", "活动大环", "指南针", "环境气象", "三轴磁力计", "秒表", "番茄钟", "系统"};
  static const char *const icons[] = {"♥", "◎", "➤", "☁", "M", "S", "P", "⚙"};
  static const uint32_t colors[] = {RED, ROSE, ORANGE, BLUE, VIOLET, GREEN, VIOLET, 0x63728AU};
  uint8_t i;

  s_list = box(s_panel, 0, 44, 240, 232, 0, 0x000000);
  lv_obj_set_style_bg_opa(s_list, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(s_list, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
  for (i = 0; i < sizeof(destinations) / sizeof(destinations[0]); i++)
  {
    lv_obj_t *row = card(s_list, 12, i * 54, 216, 46, 18);
    lv_obj_t *badge = box(row, 10, 7, 30, 30, 15, colors[i]);

    lv_obj_center(text(badge, 0, 0, &g_watch_font_ui_13, INK, icons[i]));
    text(row, 51, 12, &g_watch_font_ui_13, INK, names[i]);
    tap(row, show, destinations[i]);
  }
  lv_obj_update_layout(s_list);
  lv_obj_scroll_to_y(s_list, s_list_scroll, LV_ANIM_OFF);
}

static int16_t bearing_error(void)
{
  return (int16_t)(((int)s_heading - (int)s_target + 540) % 360 - 180);
}

static void lock_bearing(lv_event_t *event)
{
  (void)event;
  if (s_heading < 360U)
  {
    s_target = s_target < 360U ? UINT16_MAX : s_heading;
    refresh_bearing();
  }
}

static void calibrate(lv_event_t *event)
{
  (void)event;
  s_target = UINT16_MAX;
  if (s_action != NULL)
  {
    s_action(WATCH_UI_ACTION_COMPASS_CALIBRATE);
  }
}

static void draw_compass_inner(lv_event_t *event)
{
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
  lv_draw_line_dsc_t line;
  lv_area_t area;
  lv_point_t center;
  uint8_t i;

  lv_obj_get_coords(lv_event_get_target(event), &area);
  center.x = area.x1 + 78;
  center.y = area.y1 + 78;
  lv_draw_line_dsc_init(&line);
  line.color = lv_color_hex(0x28282A);
  for (i = 0; i < 60; i++)
  {
    int16_t a = (int16_t)(i * 6);
    lv_point_t start = {center.x + 48L * lv_trigo_sin(a) / LV_TRIGO_SIN_MAX,
                        center.y - 48L * lv_trigo_cos(a) / LV_TRIGO_SIN_MAX};
    lv_point_t end = {center.x + 48L * lv_trigo_sin(a + 3) / LV_TRIGO_SIN_MAX,
                      center.y - 48L * lv_trigo_cos(a + 3) / LV_TRIGO_SIN_MAX};

    lv_draw_line(ctx, &line, &start, &end);
  }
}

static void build_compass(void)
{
  lv_obj_t *obj;

  s_dial = box(s_panel, 42, 42, 156, 156, 78, 0);
  lv_obj_set_style_bg_opa(s_dial, LV_OPA_TRANSP, 0);
  lv_obj_add_event_cb(s_dial, draw_compass_inner, LV_EVENT_DRAW_MAIN_END, NULL);
  tap(s_dial, lock_bearing, 0);
  s_target_arc = ring(s_dial, 6, 6, 144, 8, 0x2C2418, ORANGE);
  text(s_dial, 73, 12, &g_watch_font_ui_13, RED, "N");
  s_values[0] = text(s_dial, 0, 0, &g_watch_font_num_22, INK, "--°");
  center_line(s_values[0], 144, 55);
  s_values[1] = text(s_dial, 0, 0, &g_watch_font_ui_13, ORANGE, "");
  center_line(s_values[1], 150, 86);
  obj = card(s_panel, 12, 214, 136, 48, 16);
  s_values[2] = text(obj, 9, 6, &g_watch_font_ui_13, ORANGE, "");
  s_values[3] = text(obj, 9, 24, &g_watch_font_ui_13, INK, "");
  tap(obj, calibrate, 0);
  obj = box(s_panel, 156, 214, 72, 48, 16, 0x2D1B46);
  lv_obj_set_style_border_width(obj, 1, 0);
  lv_obj_set_style_border_color(obj, lv_color_hex(0xBF5AF2), 0);
  lv_obj_center(text(obj, 0, 0, &g_watch_font_ui_13, 0xBF5AF2, "磁力计"));
  tap(obj, show, MAG);
  refresh_bearing();
}

static void build_magnetometer(void)
{
  static const char *const axes[] = {"X 轴 --", "Y 轴 --", "Z 轴 --"};
  static const uint32_t colors[] = {RED, GREEN, BLUE};
  uint8_t i;

  s_values[3] = text(s_panel, 16, 45, &g_watch_font_timer_38, INK, "--");
  s_values[4] = text(s_panel, 0, 0, &g_watch_font_ui_13, 0xBF5AF2, "µT");
  lv_obj_align_to(s_values[4], s_values[3], LV_ALIGN_OUT_RIGHT_BOTTOM, 8, -2);
  s_mag_valid = false;
  for (i = 0; i < 3; i++)
  {
    lv_obj_t *obj = card(s_panel, 12, 102 + i * 54, 216, 46, 14);

    s_values[i] = text(obj, 11, 6, &g_watch_font_ui_13, INK, axes[i]);
    box(obj, 12, 30, 192, 8, 4, 0x2C2C2E);
    s_bars[i] = box(obj, 12, 30, 0, 8, 4, colors[i]);
  }
}

static lv_obj_t *metric(uint8_t index, lv_coord_t x, lv_coord_t y, const char *name)
{
  lv_obj_t *obj = card(s_panel, x, y, 104, 60, 16);

  text(obj, 11, 9, &g_watch_font_ui_13, MUTED, name);
  s_values[index] = text(obj, 11, 29, &g_watch_font_ui_13, INK, "--");
  return obj;
}

static void build_environment(void)
{
  lv_obj_t *obj = card(s_panel, 12, 46, 216, 76, 18);

  s_values[0] = text(obj, 15, 15, &g_watch_font_timer_38, INK, "--");
  obj = box(obj, 151, 25, 48, 24, 12, 0x0A2645);
  s_values[4] = text(obj, 0, 0, &g_watch_font_ui_13, BLUE, "");
  center_line(s_values[4], 48, 3);
  metric(1, 12, 132, "相对湿度");
  metric(2, 124, 132, "大气压强");
  metric(3, 124, 200, "传感器");
  metric(5, 12, 200, "气压海拔");
  refresh_environment();
}

static void build_system(void)
{
  static const char *const titles[] = {"MCU", "APP", "电源", "看门狗"};
  static const char *const values[] = {"STM32F411CEU6", "0x0800C000 (464K)", "--", "PB1 TPS3823"};
  uint8_t i;

  for (i = 0; i < 4; i++)
  {
    lv_obj_t *obj = s_upgrade_enabled ? card(s_panel, 12, 45 + 43 * i, 216, 38, 14) :
                                      card(s_panel, 12, 48 + 54 * i, 216, 46, 14);

    text(obj, 11, s_upgrade_enabled ? 9 : 13, &g_watch_font_ui_13, MUTED, titles[i]);
    s_values[i] = text(obj, 0, 0, &g_watch_font_ui_13, INK,
                       (i == 1U && !s_upgrade_enabled) ? "0x08000000 (512K)" : values[i]);
    lv_obj_align(s_values[i], LV_ALIGN_RIGHT_MID, -11, 0);
  }
  if (s_upgrade_enabled)
  {
    lv_obj_t *button = box(s_panel, 12, 220, 216, 44, 22, 0x102D50);
    lv_obj_center(text(button, 0, 0, &g_watch_font_ui_13, INK, "蓝牙固件升级"));
    tap(button, show, UPGRADE);
  }
  refresh_power();
}

void watch_ui_enable_upgrade(void)
{
  s_upgrade_enabled = true;
}

void watch_ui_upgrade_failed(void)
{
  if (s_panel != NULL && s_detail == UPGRADE)
  {
    lv_label_set_text(s_values[0], "未能进入升级，请重试");
    lv_obj_set_style_text_color(s_values[0], lv_color_hex(ORANGE), 0);
  }
}

static void confirm_upgrade(lv_event_t *event)
{
  (void)event;
  if (s_action != NULL) s_action(WATCH_UI_ACTION_UPGRADE);
}

static void build_upgrade(void)
{
  lv_obj_t *obj = card(s_panel, 12, 58, 216, 126, 18);

  s_values[0] = text(obj, 0, 0, &g_watch_font_ui_13, INK, "进入蓝牙升级？");
  center_line(s_values[0], 206, 16);
  center_line(text(obj, 0, 0, &g_watch_font_ui_13, MUTED, "黑屏后请用电脑发送固件"), 206, 52);
  center_line(text(obj, 0, 0, &g_watch_font_ui_13, MUTED, "60 秒未开始将返回表盘"), 206, 79);
  obj = card(s_panel, 12, 208, 104, 48, 24);
  lv_obj_center(text(obj, 0, 0, &g_watch_font_ui_13, INK, "取消"));
  tap(obj, back_tap, 0);
  obj = box(s_panel, 124, 208, 104, 48, 24, BLUE);
  lv_obj_center(text(obj, 0, 0, &g_watch_font_ui_13, INK, "确认升级"));
  tap(obj, confirm_upgrade, 0);
}

static uint32_t timer_now(void)
{
  return lv_tick_get() + s_stopped_time;
}

static uint32_t stopwatch_ms(void)
{
  return s_sw_elapsed + (s_sw_running ? timer_now() - s_sw_start : 0U);
}

static uint32_t focus_ms(void)
{
  uint32_t elapsed = s_focus_running ? timer_now() - s_focus_start : 0;

  return elapsed < s_focus_left ? s_focus_left - elapsed : 0;
}

uint32_t watch_ui_focus_remaining(void)
{
  return s_focus_running ? focus_ms() : 0U;
}

static void update_timer(void)
{
  uint32_t value;

  if (s_focus_running && focus_ms() == 0U)
  {
    s_focus_running = false;
    s_focus_left = 0;
    if (!s_dnd && s_notice != NULL)
    {
      s_notice_ms = lv_tick_get();
      lv_obj_clear_flag(s_notice, LV_OBJ_FLAG_HIDDEN);
      lv_disp_trig_activity(NULL);
    }
    s_shown = UINT32_MAX;
  }
  if (s_panel == NULL || (s_detail != FOCUS && s_detail != STOPWATCH))
  {
    return;
  }
  if (s_detail == FOCUS)
  {
    value = (focus_ms() + 999U) / 1000U;
    if (s_shown != value)
    {
      const char *status = value == 0 ? "本轮专注已完成" :
                           s_focus_running ? "专注中" : "专注倒计时 · 轻触开始";

      lv_label_set_text_fmt(s_values[0], "%02lu:%02lu", (unsigned long)(value / 60U), (unsigned long)(value % 60U));
      lv_label_set_text(s_values[1], status);
      lv_label_set_text(s_timer_primary, s_focus_running ? "暂停" : "开始");
    }
  }
  else
  {
    value = stopwatch_ms() / 100U;
    if (s_shown != value)
    {
      lv_label_set_text_fmt(s_values[0], "%02lu:%02lu.%lu", (unsigned long)(value / 600U),
                            (unsigned long)((value / 10U) % 60U), (unsigned long)(value % 10U));
    }
  }
  s_shown = value;
}

static void show_lap(void)
{
  if (s_lap_count != 0U)
  {
    lv_label_set_text_fmt(s_values[1], "第 %lu 圈  %lu.%01lu s",
                          (unsigned long)s_lap_count, (unsigned long)(s_lap / 1000U),
                          (unsigned long)(s_lap / 100U % 10U));
  }
  else
  {
    lv_label_set_text(s_values[1], "");
  }
}

static void timer_tap(lv_event_t *event)
{
  bool start = (uintptr_t)lv_event_get_user_data(event) != 0U;

  if (s_detail == FOCUS)
  {
    lv_obj_add_flag(s_notice, LV_OBJ_FLAG_HIDDEN);
    if (!start)
    {
      s_focus_running = false;
      s_focus_left = FOCUS_MS;
    }
    else if (s_focus_running)
    {
      s_focus_left = focus_ms();
      s_focus_running = false;
    }
    else
    {
      if (s_focus_left == 0)
      {
        s_focus_left = FOCUS_MS;
      }
      s_focus_start = timer_now();
      s_focus_running = true;
    }
  }
  else
  {
    if (!start)
    {
      if (s_sw_running)
      {
        s_lap = stopwatch_ms();
        s_lap_count++;
      }
      else
      {
        s_sw_elapsed = 0;
        s_lap_count = 0;
      }
    }
    else if (s_sw_running)
    {
      s_sw_elapsed = stopwatch_ms();
      s_sw_running = false;
    }
    else
    {
      s_sw_start = timer_now();
      s_sw_running = true;
    }
    lv_label_set_text(s_timer_primary, s_sw_running ? "暂停" : "开始");
    lv_label_set_text(s_timer_secondary, s_sw_running ? "计圈" : "复位");
    show_lap();
  }
  s_shown = UINT32_MAX;
  update_timer();
}

static void build_timer(bool focus)
{
  lv_obj_t *obj;

  s_values[0] = text(s_panel, 0, 0, &g_watch_font_timer_38, 0xFFFFFF, "");
  center_line(s_values[0], 240, 105);
  s_values[1] = text(s_panel, 0, 0, &g_watch_font_ui_13, focus ? 0xC9A4EF : MUTED, "");
  center_line(s_values[1], 240, 156);
  obj = box(s_panel, 12, 208, 104, 48, 24, 0x262629);
  s_timer_secondary = text(obj, 0, 0, &g_watch_font_ui_13, INK, focus ? "重置" : (s_sw_running ? "计圈" : "复位"));
  lv_obj_center(s_timer_secondary);
  tap(obj, timer_tap, 0);
  obj = box(s_panel, 124, 208, 104, 48, 24, focus ? VIOLET : GREEN);
  s_timer_primary = text(obj, 0, 0, &g_watch_font_ui_13, focus ? INK : 0x041F0D,
                        (focus ? s_focus_running : s_sw_running) ? "暂停" : "开始");
  center_line(s_timer_primary, 100, 14);
  tap(obj, timer_tap, 1);
  if (!focus)
  {
    show_lap();
  }
  s_shown = UINT32_MAX;
  update_timer();
}

static void power_tap(lv_event_t *event)
{
  uint8_t action = (uint8_t)(uintptr_t)lv_event_get_user_data(event);

  back();
  if (s_action != NULL)
  {
    s_action(action);
  }
}

static void build_power(void)
{
  lv_obj_t *obj;

  text(s_panel, 23, 72, &g_watch_font_ui_13, INK, "只关闭屏幕，或关闭手表。");
  obj = card(s_panel, 12, 208, 104, 48, 24);
  lv_obj_center(text(obj, 0, 0, &g_watch_font_ui_13, INK, "只息屏"));
  tap(obj, power_tap, WATCH_UI_ACTION_SLEEP_SCREEN);
  obj = box(s_panel, 124, 208, 104, 48, 24, 0x6C2137);
  lv_obj_center(text(obj, 0, 0, &g_watch_font_ui_13, INK, "确认关机"));
  tap(obj, power_tap, WATCH_UI_ACTION_SHUTDOWN);
}

static void open_page(page_t page, page_t back_page)
{
  static const char *const titles[PAGE_COUNT] = {
    "", "", "", "", "", "应用", "指南针", "磁力计", "环境", "秒表", "番茄钟", "系统", "电源", "蓝牙", "固件升级"
  };
  static const uint32_t colors[PAGE_COUNT] = {
    0, 0, 0, 0, 0, INK, ORANGE, 0xBF5AF2, BLUE, GREEN, VIOLET, INK, RED, BLUE, BLUE
  };

  if (s_panel != NULL)
  {
    if (s_detail == APPS && page != s_launcher_back && s_list != NULL)
    {
      s_list_scroll = lv_obj_get_scroll_y(s_list);
    }
    lv_obj_del(s_panel);
    s_panel = NULL;
    s_panel_clock = NULL;
    s_list = NULL;
    s_dial = NULL;
    s_target_arc = NULL;
    memset(s_values, 0, sizeof(s_values));
  }
  if (page < APPS)
  {
    s_tile_back = page == HEART || page == ACTIVITY ? back_page : FACE;
    show_tile(page);
    return;
  }
  s_detail = page;
  s_detail_back = page == APPS ? s_launcher_back : back_page;
  s_panel = box(lv_scr_act(), 0, 0, 240, 280, 0, 0);
  lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(s_panel, edge, LV_EVENT_ALL, NULL);
  s_panel_clock = topbar(s_panel, titles[page], colors[page]);
  switch (page)
  {
    case APPS: build_apps(); break;
    case COMPASS: build_compass(); break;
    case MAG: build_magnetometer(); break;
    case ENV: build_environment(); break;
    case STOPWATCH: build_timer(false); break;
    case FOCUS: build_timer(true); break;
    case SYSTEM: build_system(); break;
    case UPGRADE: build_upgrade(); break;
    case POWER: build_power(); break;
    case BLUETOOTH:
      center_line(text(s_panel, 0, 0, &g_watch_font_ui_13, MUTED, "蓝牙校时"), 220, 60);
      s_values[2] = text(s_panel, 0, 0, &g_watch_font_timer_38, INK, "");
      center_line(s_values[2], 232, 90);
      refresh_sync_clock();
      s_values[1] = text(s_panel, 0, 0, &g_watch_font_ui_13, BLUE, "等待校时");
      center_line(s_values[1], 220, 151);
      s_values[0] = text(s_panel, 0, 0, &g_watch_font_ui_13, MUTED, "");
      center_line(s_values[0], 220, 211);
      lv_label_set_text_fmt(s_values[0], "蓝牙 RX %lu 字节", (unsigned long)s_rx);
      break;
    default: break;
  }
}

static void format_temperature(lv_obj_t *label, bool with_units)
{
  unsigned magnitude = (unsigned)(s_temp < 0 ? -(int)s_temp : s_temp);

  lv_label_set_text_fmt(label, with_units ? "%s%u.%u°C" : "%s%u.%u",
                        s_temp < 0 ? "-" : "", magnitude / 10U, magnitude % 10U);
}

static void refresh_environment(void)
{
  unsigned magnitude = (unsigned)(s_temp < 0 ? -(int)s_temp : s_temp);

  if (s_env_valid && s_pressure_valid)
  {
    lv_label_set_text_fmt(s_stack_env, "%s%u.%u°C  %u%% · %lu hPa", s_temp < 0 ? "-" : "",
                          magnitude / 10U, magnitude % 10U, (unsigned)(s_rh / 10U),
                          (unsigned long)(s_pressure / 100U));
  }
  else if (s_env_valid)
  {
    format_temperature(s_stack_env, true);
  }
  else
  {
    lv_label_set_text(s_stack_env, "-- °C");
  }
  if (s_panel == NULL || s_detail != ENV)
  {
    return;
  }
  if (s_env_valid)
  {
    format_temperature(s_values[0], true);
    lv_label_set_text_fmt(s_values[1], "%u %%RH", (unsigned)((s_rh + 5U) / 10U));
  }
  else
  {
    lv_label_set_text(s_values[0], "-- °C");
    lv_label_set_text(s_values[1], "-- %RH");
  }
  if (s_pressure_valid)
  {
    // 按标准大气压估算气压海拔，天气变化也会改变读数。
    float height = 44330.0f * (1.0f - powf((float)s_pressure / 101325.0f, 0.1903f));
    long meters = (long)(height + (height < 0.0f ? -0.5f : 0.5f));

    lv_label_set_text_fmt(s_values[2], "%lu hPa", (unsigned long)((s_pressure + 50U) / 100U));
    lv_label_set_text_fmt(s_values[5], "%s%ld m", meters > 0 ? "+" : "", meters);
  }
  else
  {
    lv_label_set_text(s_values[2], "-- hPa");
    lv_label_set_text(s_values[5], "-- m");
  }
  lv_label_set_text(s_values[3], s_env_valid && s_pressure_valid ? "正常在线" : "等待数据");
  lv_label_set_text(s_values[4], s_env_valid ? "已采样" : "--");
}

static void refresh_power(void)
{
  const bool valid = s_percent <= 100U;

  uint32_t color;
  // 低电量提示设回差，避免估算值在阈值边缘闪烁。
  if (!valid || s_percent >= 15U) s_low_battery = false;
  else if (s_percent <= 10U) s_low_battery = true;
  color = s_low_battery ? RED : GREEN;
  lv_obj_set_style_text_color(s_dock_power, lv_color_hex(color), 0);
  lv_obj_set_style_text_color(s_control_percent, lv_color_hex(color), 0);
  lv_obj_set_style_text_color(s_control_voltage, lv_color_hex(color), 0);
  lv_obj_set_style_arc_color(s_battery_arc, lv_color_hex(color), LV_PART_INDICATOR);
  if (valid)
  {
    lv_label_set_text_fmt(s_dock_power, "%u%%", (unsigned)s_percent);
    lv_label_set_text_fmt(s_control_percent, "%u%%", (unsigned)s_percent);
  }
  else
  {
    lv_label_set_text(s_dock_power, "--%");
    lv_label_set_text(s_control_percent, "--%");
  }
  if (valid && s_battery_mv != 0U)
  {
    lv_label_set_text_fmt(s_control_voltage, s_low_battery ? "电量低 %u%% · %u.%02uV" :
                          "PA1 电池 %u%% · %u.%02uV", (unsigned)s_percent,
                          (unsigned)(s_battery_mv / 1000U), (unsigned)(s_battery_mv / 10U % 100U));
  }
  else if (valid)
  {
    lv_label_set_text_fmt(s_control_voltage, "PA1 电池 %u%%", (unsigned)s_percent);
  }
  else
  {
    lv_label_set_text(s_control_voltage, "PA1 电池 --");
  }
  lv_arc_set_value(s_battery_arc, valid ? s_percent : 0);
  if (s_panel != NULL && s_detail == SYSTEM)
  {
    if (valid && s_battery_mv != 0U)
    {
      lv_label_set_text_fmt(s_values[2], "PA1 %u.%02uV · PA3 ON",
                            (unsigned)(s_battery_mv / 1000U), (unsigned)(s_battery_mv / 10U % 100U));
    }
    else
    {
      lv_label_set_text(s_values[2], "PA1 -- · PA3 ON");
    }
  }
}

static void refresh_bearing(void)
{
  static const char *const dirs[] = {"北 N", "东北 NE", "东 E", "东南 SE", "南 S", "西南 SW", "西 W", "西北 NW"};
  static const char *const states[] = {"点击下方校准", "等待采样", "请平放手表", "平放慢转一圈", "磁北航向", "请重新校准", "磁场不稳"};
  bool ready = s_heading < 360U;
  unsigned index = ready ? ((unsigned)s_heading * 8U + 180U) / 360U % 8U : 0U;

  if (s_stack_heading == NULL)
  {
    return;
  }
  if (ready)
  {
    lv_label_set_text_fmt(s_stack_heading, "%03u°  %s", (unsigned)s_heading, dirs[index]);
  }
  else
  {
    lv_label_set_text(s_stack_heading, "--°");
  }
  if (s_dial == NULL)
  {
    return;
  }
  if (ready)
  {
    lv_label_set_text_fmt(s_values[0], "%u°", (unsigned)s_heading);
    lv_label_set_text(s_values[1], dirs[index]);
  }
  else
  {
    lv_label_set_text(s_values[0], "--°");
    lv_label_set_text(s_values[1], states[s_compass_state]);
  }
  if (ready && s_target < 360U)
  {
    int error = bearing_error();
    unsigned relative = (unsigned)(360 - error) % 360U;

    lv_arc_set_angles(s_target_arc, (relative + 345U) % 360U, (relative + 15U) % 360U);
    lv_label_set_text_fmt(s_values[2], "锁定目标 %u°", (unsigned)s_target);
    lv_label_set_text_fmt(s_values[3], "%s %u°", error < 0 ? "偏左" : "偏右",
                          (unsigned)(error < 0 ? -error : error));
  }
  else
  {
    lv_arc_set_angles(s_target_arc, 0, 0);
    lv_label_set_text(s_values[2], "点表盘锁定");
    lv_label_set_text(s_values[3], "点此校准");
  }
}

uint8_t watch_ui_heart_is_open(void)
{
  return s_panel == NULL && s_track != NULL && active_tile() == HEART;
}

static void tick(lv_timer_t *timer)
{
  (void)timer;
  update_timer();
  if (s_pulse_held && lv_tick_elaps(s_last_valid_ms) >= 2000U)
  {
    watch_ui_set_pulse(0U, 0U);
  }
  if (!lv_obj_has_flag(s_notice, LV_OBJ_FLAG_HIDDEN) &&
      (s_dnd || lv_tick_elaps(s_notice_ms) >= 8000U))
  {
    lv_obj_add_flag(s_notice, LV_OBJ_FLAG_HIDDEN);
  }
  if (s_panel == NULL && active_tile() == HEART)
  {
    lv_coord_t point = LV_CHART_POINT_NONE;
    lv_coord_t low = 4095;
    lv_coord_t high = 0;
    lv_coord_t *samples;
    uint8_t i;

    if (s_gate != 0U)
    {
      point = (lv_coord_t)(s_raw / 16U);
    }
    lv_chart_set_next_value(s_chart, s_series, point);
    samples = lv_chart_get_y_array(s_chart, s_series);
    for (i = 0; i < CHART_POINTS; i++)
    {
      if (samples[i] != LV_CHART_POINT_NONE)
      {
        low = LV_MIN(low, samples[i]);
        high = LV_MAX(high, samples[i]);
      }
    }
    if (low <= high)
    {
      lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, LV_MAX(0, low - 16), high + 16);
    }
  }
}

void watch_ui_create(void)
{
  static const uint8_t positions[APPS][2] = {{1, 1}, {1, 2}, {1, 0}, {0, 1}, {2, 1}};
  static const lv_dir_t dirs[APPS] = {LV_DIR_ALL, LV_DIR_TOP, LV_DIR_BOTTOM, LV_DIR_RIGHT, LV_DIR_LEFT};
  lv_obj_t *screen = lv_scr_act();
  uint8_t i;

  lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  s_track = lv_tileview_create(screen);
  lv_obj_set_size(s_track, 240, 280);
  lv_obj_set_scrollbar_mode(s_track, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_style_bg_color(s_track, lv_color_black(), 0);
  for (i = 0; i < APPS; i++)
  {
    s_tiles[i] = lv_tileview_add_tile(s_track, positions[i][0], positions[i][1], dirs[i]);
    lv_obj_clear_flag(s_tiles[i], LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(s_tiles[i], 0, 0);
    lv_obj_set_style_bg_color(s_tiles[i], lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_tiles[i], LV_OPA_COVER, 0);
  }
  build_face(s_tiles[FACE]);
  build_stack(s_tiles[STACK]);
  build_control(s_tiles[CONTROL]);
  build_heart(s_tiles[HEART]);
  build_activity(s_tiles[ACTIVITY]);
  lv_obj_add_event_cb(s_track, tile_changed, LV_EVENT_VALUE_CHANGED, NULL);
  s_torch = box(screen, 0, 0, 240, 280, 0, 0xFFFFFF);
  lv_obj_add_flag(s_torch, LV_OBJ_FLAG_HIDDEN);
  tap(s_torch, close_torch, 0);
  // 顶层横幅只负责提示，不截获用户触摸。
  s_notice = box(lv_layer_top(), 39, 6, 162, 28, 14, 0x482270);
  lv_obj_clear_flag(s_notice, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_center(text(s_notice, 0, 0, &g_watch_font_ui_13, INK, "本轮专注已完成"));
  lv_obj_add_flag(s_notice, LV_OBJ_FLAG_HIDDEN);
  show_tile(FACE);
  refresh_environment();
  refresh_power();
  lv_timer_create(tick, 100U, NULL);
}

void watch_ui_return_home(void)
{
  if (s_track != NULL)
  {
    lv_obj_add_flag(s_torch, LV_OBJ_FLAG_HIDDEN);
    s_list_scroll = 0;
    open_page(FACE, FACE);
  }
}

uint8_t watch_ui_timer_is_running(void)
{
  return s_sw_running || s_focus_running;
}

void watch_ui_add_stopped_time(uint32_t milliseconds)
{
  s_stopped_time += milliseconds;
}

uint8_t watch_ui_set_clock(uint8_t hour, uint8_t minute, uint8_t second)
{
  uint8_t i;

  if (s_track == NULL || hour > 23U || minute > 59U || second > 59U)
  {
    return 0;
  }
  if (hour != s_hour || minute != s_minute || second != s_second)
  {
    uint8_t minute_changed = hour != s_hour || minute != s_minute;

    s_hour = hour;
    s_minute = minute;
    s_second = second;
    refresh_sync_clock();
    if (!minute_changed) return 1;
    for (i = 0; i < APPS; i++)
    {
      show_clock(s_tile_clock[i]);
    }
    show_clock(s_panel_clock);
  }
  return 1;
}

void watch_ui_set_date(uint8_t month, uint8_t day, uint8_t weekday)
{
  static const char *const names[] = {"一", "二", "三", "四", "五", "六", "日"};

  if (s_date == NULL || month < 1 || month > 12 || day < 1 || day > 31 || weekday < 1 || weekday > 7 ||
      (s_month == month && s_day == day && s_weekday == weekday))
  {
    return;
  }
  s_month = month;
  s_day = day;
  s_weekday = weekday;
  lv_label_set_text_fmt(s_date, "✦ %u月%u日 周%s", (unsigned)month, (unsigned)day, names[weekday - 1]);
}

void watch_ui_clock_error(void)
{
  uint8_t i;

  s_hour = UINT8_MAX;
  s_minute = UINT8_MAX;
  s_second = UINT8_MAX;
  refresh_sync_clock();
  for (i = 0; i < APPS; i++)
  {
    show_clock(s_tile_clock[i]);
  }
  show_clock(s_panel_clock);
}

void watch_ui_set_wrist_raises(uint32_t count)
{
  // 当前画稿没有抬腕次数栏，保留平台调用接口。
  (void)count;
}

void watch_ui_set_steps(uint32_t steps, uint8_t available)
{
  uint32_t shown = available ? steps : UINT32_MAX;

  if (s_steps_label == NULL || s_steps == shown)
  {
    return;
  }
  s_steps = shown;
  if (available)
  {
    unsigned progress = steps >= STEP_GOAL ? 100U : (unsigned)(steps * 100U / STEP_GOAL);

    lv_label_set_text_fmt(s_steps_label, "%lu", (unsigned long)steps);
    lv_label_set_text_fmt(s_step_percent, "%u%% 目标", progress);
    // 仅作活动量估算，默认步长 70 cm，每步约 0.04 kcal。
    unsigned long hundredths = ((unsigned long)steps * 7UL + 50UL) / 100UL;
    lv_label_set_text_fmt(s_distance, "%lu.%02lu km", hundredths / 100UL, hundredths % 100UL);
    lv_label_set_text_fmt(s_kcal, "%lu kcal", ((unsigned long)steps + 12UL) / 25UL);
    lv_arc_set_value(s_steps_arc, progress);
  }
  else
  {
    lv_label_set_text(s_steps_label, "--");
    lv_label_set_text(s_step_percent, "-- 目标");
    lv_label_set_text(s_kcal, "-- kcal");
    lv_label_set_text(s_distance, "-- km");
    lv_arc_set_value(s_steps_arc, 0);
  }
}

static const char *const optical_states[] = {
  "等待采样", "未贴合", "运动中", "光线有干扰", "等待读数稳定", "静止采集中"
};

static void clear_current(void)
{
  s_bpm = 0U;
  s_pulse_held = false;
  lv_label_set_text(s_heart_bpm, "--");
  lv_obj_set_style_text_color(s_heart_bpm, lv_color_hex(INK), 0);
  lv_label_set_text(s_optical_status, optical_states[s_gate]);
  lv_arc_set_value(s_face_optical, 0);
  if (s_bpm_recent && (s_measure_paused || s_gate == 0U || s_gate == 5U))
  {
    lv_label_set_text(s_face_heart, "上次");
    lv_label_set_text_fmt(s_face_bpm, "%u", (unsigned)s_bpm_recent);
    lv_label_set_text_fmt(s_stack_bpm, "上次 %u BPM · 点击测量", (unsigned)s_bpm_recent);
  }
  else
  {
    lv_label_set_text(s_face_heart, "♥");
    lv_label_set_text(s_face_bpm, "--");
    lv_label_set_text(s_stack_bpm, "-- BPM · 点击测量");
  }
}

void watch_ui_pulse_paused(void)
{
  if (s_heart_bpm == NULL || s_measure_paused) return;
  s_measure_paused = true;
  s_gate = 0U;
  s_raw = 0U;
  clear_current();
  lv_chart_set_all_value(s_chart, s_series, LV_CHART_POINT_NONE);
}

void watch_ui_set_optical(uint16_t raw_counts, uint8_t gate_state)
{
  if (s_optical_status == NULL) return;
  s_measure_paused = false;
  s_raw = raw_counts;
  if (gate_state >= sizeof(optical_states) / sizeof(optical_states[0])) gate_state = 0U;
  if (s_gate != gate_state)
  {
    s_gate = gate_state;
    if (!s_pulse_held) lv_label_set_text(s_optical_status, optical_states[s_gate]);
    if (s_gate != 5U) watch_ui_set_pulse(0U, 0U);
  }
}

void watch_ui_set_pulse(uint8_t bpm, uint32_t day_key)
{
  if (s_heart_bpm == NULL) return;
  if (day_key && day_key != s_bpm_day)
  {
    s_bpm_day = day_key;
    s_bpm_low = 0U;
    s_bpm_high = 0U;
    s_bpm_recent = 0U;
    lv_label_set_text(s_recent_bpm, "-- BPM");
    lv_label_set_text(s_bpm_range, "--");
    clear_current();
  }
  if (s_gate != 5U || bpm < 40U || bpm > 150U) bpm = 0U;
  if (!bpm)
  {
    if (!s_bpm && !s_pulse_held) return;
    // 短时缺样仅保留灰色历史提示，实时快照始终为无效。
    if ((s_gate == 0U || s_gate == 5U) && lv_tick_elaps(s_last_valid_ms) < 2000U)
    {
      if (!s_pulse_held)
      {
        clear_current();
        s_pulse_held = true;
        lv_label_set_text_fmt(s_heart_bpm, "%u", (unsigned)s_bpm_recent);
        lv_obj_set_style_text_color(s_heart_bpm, lv_color_hex(MUTED), 0);
        lv_label_set_text(s_optical_status, "上次读数 · 重新采样");
      }
      return;
    }
    clear_current();
    return;
  }
  s_last_valid_ms = lv_tick_get();
  if (bpm == s_bpm && !s_pulse_held) return;
  s_pulse_held = false;
  s_bpm = bpm;
  lv_obj_set_style_text_color(s_heart_bpm, lv_color_hex(INK), 0);
  lv_label_set_text(s_optical_status, "周期一致");
  lv_label_set_text(s_face_heart, "♥");
  lv_label_set_text_fmt(s_face_bpm, "%u", (unsigned)bpm);
  lv_label_set_text_fmt(s_heart_bpm, "%u", (unsigned)bpm);
  lv_label_set_text_fmt(s_stack_bpm, "%u BPM · 静止估算", (unsigned)bpm);
  lv_arc_set_value(s_face_optical, (int16_t)(bpm * 100U / 150U));
  s_bpm_recent = bpm;
  lv_label_set_text_fmt(s_recent_bpm, "%u BPM", (unsigned)bpm);
  if (s_bpm_day && (!s_bpm_low || bpm < s_bpm_low || bpm > s_bpm_high))
  {
    if (!s_bpm_low || bpm < s_bpm_low) s_bpm_low = bpm;
    if (bpm > s_bpm_high) s_bpm_high = bpm;
    lv_label_set_text_fmt(s_bpm_range, "%u-%u", (unsigned)s_bpm_low, (unsigned)s_bpm_high);
  }
}

void watch_ui_set_battery_voltage(uint8_t percent, uint16_t millivolts, uint8_t available)
{
  uint8_t value = available && percent <= 100U ? percent : UINT8_MAX;

  if (s_dock_power != NULL && (s_percent != value || s_battery_mv != millivolts))
  {
    s_percent = value;
    s_battery_mv = millivolts;
    refresh_power();
  }
}

void watch_ui_set_battery(uint8_t percent, uint8_t available)
{
  watch_ui_set_battery_voltage(percent, 0, available);
}

void watch_ui_set_temperature_humidity(int16_t temperature_x10, uint16_t humidity_x10, uint8_t available)
{
  bool valid = available != 0;

  if (s_stack_env != NULL && (valid != s_env_valid || s_temp != temperature_x10 || s_rh != humidity_x10))
  {
    s_env_valid = valid;
    s_temp = temperature_x10;
    s_rh = humidity_x10;
    refresh_environment();
  }
}

void watch_ui_set_pressure(uint32_t pressure_pa, uint8_t available)
{
  bool valid = available != 0;

  if (s_stack_env != NULL && (valid != s_pressure_valid || s_pressure != pressure_pa))
  {
    s_pressure_valid = valid;
    s_pressure = pressure_pa;
    refresh_environment();
  }
}

void watch_ui_set_ble_rx_bytes(uint32_t rx_bytes)
{
  if (s_control_pill != NULL && s_rx != rx_bytes)
  {
    s_rx = rx_bytes;
    if (!s_dnd)
    {
      lv_label_set_text_fmt(s_control_pill, "蓝牙 RX %lu", (unsigned long)rx_bytes);
    }
    if (s_panel != NULL && s_detail == BLUETOOTH)
    {
      lv_label_set_text_fmt(s_values[0], "蓝牙 RX %lu 字节", (unsigned long)rx_bytes);
    }
  }
}

uint8_t watch_ui_compass_is_open(void)
{
  return s_dial != NULL || (s_panel == NULL && s_track != NULL && active_tile() == STACK);
}

void watch_ui_set_compass(watch_ui_compass_state_t state, uint16_t heading_deg)
{
  uint16_t shown = state == WATCH_UI_COMPASS_READY && heading_deg < 360U ? heading_deg : UINT16_MAX;

  if ((unsigned)state <= WATCH_UI_COMPASS_DISTURBED && (state != s_compass_state || shown != s_heading))
  {
    s_compass_state = state;
    s_heading = shown;
    refresh_bearing();
  }
}

uint8_t watch_ui_magnetometer_is_open(void)
{
  return s_panel != NULL && s_detail == MAG;
}

void watch_ui_set_magnetometer(int16_t x_x10, int16_t y_x10, int16_t z_x10, uint8_t available)
{
  static const char *const axes[] = {"X", "Y", "Z"};
  const int16_t field[] = {x_x10, y_x10, z_x10};
  const bool valid = available != 0U;
  float strength_squared = 0.0f;
  uint8_t i;

  if (!watch_ui_magnetometer_is_open() ||
      (valid == s_mag_valid && (!valid || memcmp(field, s_mag, sizeof(field)) == 0)))
  {
    return;
  }
  s_mag_valid = valid;
  memcpy(s_mag, field, sizeof(field));
  for (i = 0; i < 3; i++)
  {
    const int32_t value = field[i];
    const unsigned magnitude = (unsigned)(value < 0 ? -value : value);
    // 条长对应绝对值，超过 50 µT 时保持满格。
    lv_obj_set_width(s_bars[i], valid ? (lv_coord_t)(LV_MIN(magnitude, 500U) * 192U / 500U) : 0);
    if (valid)
    {
      lv_label_set_text_fmt(s_values[i], "%s 轴  %s%u.%u µT", axes[i], value < 0 ? "-" : "+",
                            magnitude / 10U, magnitude % 10U);
      strength_squared += (float)value * (float)value;
    }
    else
    {
      lv_label_set_text_fmt(s_values[i], "%s 轴 --", axes[i]);
    }
  }
  if (valid)
  {
    const unsigned total = (unsigned)(sqrtf(strength_squared) + 0.5f);
    lv_label_set_text_fmt(s_values[3], "%u.%u", total / 10U, total % 10U);
  }
  else
  {
    lv_label_set_text(s_values[3], "--");
  }
  lv_obj_align_to(s_values[4], s_values[3], LV_ALIGN_OUT_RIGHT_BOTTOM, 8, -2);
}

void watch_ui_set_action_cb(watch_ui_action_cb_t cb)
{
  s_action = cb;
}
