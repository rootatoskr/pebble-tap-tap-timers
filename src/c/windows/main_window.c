#include "main_window.h"

#include "../modules/format.h"
#include "../modules/idle.h"
#include "../modules/launch.h"
#include "../modules/settings.h"
#include "../modules/theme.h"
#include "../modules/timers.h"
#include "../modules/vibes.h"
#include "alarm_window.h"
#include "editor_window.h"

#define ROW_ACTIVE_H 44
#define ROW_PRESET_H 36
#define HEADER_MISSED_H 24
#define TOAST_H 32
#define TOAST_MS 1500
#define GUARD_MS 700
#define PRESET_COUNT SETTINGS_PRESET_COUNT
#define ARROW_W 14
#define ARROW_H 9
#define ARROW_GAP 4

enum {
  SECTION_ACTIVE,
  SECTION_PRESETS,
  SECTION_COUNT,
};

// The "→" glyph exists in the system font but renders in a fixed blue, ignoring the text color,
// so the arrow is a filled path drawn in the row's foreground color.
static GPoint s_arrow_points[] = {{0, 3}, {8, 3}, {8, 0}, {13, 4}, {8, 8}, {8, 5}, {0, 5}};
static const GPathInfo s_arrow_info = {.num_points = ARRAY_LENGTH(s_arrow_points), .points = s_arrow_points};
static GPath *s_arrow;

static Window *s_window;
static StatusBarLayer *s_status_bar;
static MenuLayer *s_menu;
static TextLayer *s_toast;
static AppTimer *s_toast_timer;
static uint8_t s_order[TIMERS_MAX];
static int s_active_count;
static bool s_missed_alarm;
static AppTimer *s_guard_timer;
static int s_pending_select = -1;

static void prv_guard_release(void *data) {
  s_guard_timer = NULL;
}

// One guard for start and reset, so a double press cannot start two timers or reset a fresh one.
// It is an app_timer, not a time_ms() difference: in the emulator time_ms() returned seconds and
// milliseconds out of step (a -699 ms difference), and wall time also jumps on a time change.
static bool prv_guard_pass(void) {
  if (s_guard_timer) {
    APP_LOG(APP_LOG_LEVEL_DEBUG, "main: guard ignored a press");
    return false;
  }
  s_guard_timer = app_timer_register(GUARD_MS, prv_guard_release, NULL);
  return true;
}

static void prv_refresh(void) {
  s_active_count = timers_core_display_order(timers_get(0), TIMERS_MAX, s_order);
  // Every state but paused shows a value that changes each second (remaining time or "+m:ss").
  bool counting = false;
  for (int i = 0; i < s_active_count; i++) {
    if (timers_get(s_order[i])->state != TIMER_PAUSED) {
      counting = true;
    }
  }
  // Covered by the editor or the alarm screen, this window leaves the tick rate to the top one.
  if (s_window && window_stack_get_top_window() == s_window) {
    timers_set_second_ticks(counting);
  }
  if (s_menu) {
    menu_layer_reload_data(s_menu);
  }
}

static void prv_toast_hide(void *data) {
  s_toast_timer = NULL;
  layer_set_hidden(text_layer_get_layer(s_toast), true);
}

static void prv_toast_show(const char *text) {
  text_layer_set_text(s_toast, text);
  layer_set_hidden(text_layer_get_layer(s_toast), false);
  if (s_toast_timer) {
    app_timer_cancel(s_toast_timer);
  }
  s_toast_timer = app_timer_register(TOAST_MS, prv_toast_hide, NULL);
}

static uint16_t prv_num_sections(MenuLayer *menu, void *ctx) {
  return SECTION_COUNT;
}

static uint16_t prv_num_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return section == SECTION_ACTIVE ? (uint16_t)s_active_count : PRESET_COUNT;
}

static int16_t prv_cell_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return index->section == SECTION_ACTIVE ? ROW_ACTIVE_H : ROW_PRESET_H;
}

static int16_t prv_header_height(MenuLayer *menu, uint16_t section, void *ctx) {
  return section == SECTION_ACTIVE && s_missed_alarm ? HEADER_MISSED_H : 0;
}

static void prv_draw_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
  if (section != SECTION_ACTIVE || !s_missed_alarm) {
    return;
  }
  GRect b = layer_get_bounds(cell);
  graphics_context_set_text_color(ctx, theme_get()->fg);
  graphics_draw_text(ctx, "Alarm may have been missed", fonts_get_system_font(FONT_KEY_GOTHIC_18),
                     GRect(4, 0, b.size.w - 8, b.size.h), GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter,
                     NULL);
}

static void prv_draw_active(GContext *ctx, const Layer *cell, const Timer *t) {
  GRect b = layer_get_bounds(cell);
  int64_t now = time(NULL);
  char left[16];
  char right[24];
  int32_t remaining = t->state == TIMER_PAUSED ? (int32_t)t->remaining_s : (int32_t)((int64_t)t->end_at - now);
  if (t->state == TIMER_OVERTIME) {
    left[0] = '+';
    fmt_duration(left + 1, sizeof(left) - 1, -remaining);
  } else {
    fmt_duration(left, sizeof(left), remaining);
  }
  if (t->state == TIMER_RUNNING) {
    time_t end = t->end_at;
    struct tm *lt = localtime(&end);
    fmt_clock(right, sizeof(right), lt->tm_hour, lt->tm_min, clock_is_24h_style());
  } else if (t->state == TIMER_PAUSED) {
    snprintf(right, sizeof(right), "Paused");
  } else if (t->state == TIMER_RINGING) {
    snprintf(right, sizeof(right), "Ringing");
  } else {
    snprintf(right, sizeof(right), "Overtime");
  }
  graphics_draw_text(ctx, left, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GRect(6, 2, b.size.w / 2 + 10, 34),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  GRect right_box = GRect(b.size.w / 2, 12, b.size.w / 2 - 6, 24);
  graphics_draw_text(ctx, right, small, right_box, GTextOverflowModeFill, GTextAlignmentRight, NULL);
  if (t->state == TIMER_RUNNING) {
    GSize text = graphics_text_layout_get_content_size(right, small, right_box, GTextOverflowModeFill,
                                                       GTextAlignmentRight);
    int16_t x = right_box.origin.x + right_box.size.w - text.w - ARROW_GAP - ARROW_W;
    int16_t y = right_box.origin.y + 7;
    const ThemePalette *p = theme_get();
    graphics_context_set_fill_color(ctx, menu_cell_layer_is_highlighted(cell) ? p->highlight_fg : p->fg);
    gpath_move_to(s_arrow, GPoint(x, y));
    gpath_draw_filled(ctx, s_arrow);
  }
}

static void prv_draw_row(GContext *ctx, const Layer *cell, MenuIndex *index, void *data) {
  if (index->section == SECTION_ACTIVE) {
    prv_draw_active(ctx, cell, timers_get(s_order[index->row]));
    return;
  }
  char title[12];
  fmt_preset(title, sizeof(title), settings_get()->presets_min[index->row]);
  menu_cell_basic_draw(ctx, cell, title, NULL, NULL);
}

// Without animation: an animated scroll was lost both when the active section first appeared
// (the first timer) and when it started in appear during the transition from the editor; the
// selection moved but the list stayed where it was.
static void prv_select_to_timer(int slot) {
  // While the editor covers this window the menu does not scroll, so the move waits for appear.
  if (window_stack_get_top_window() != s_window) {
    s_pending_select = slot;
    return;
  }
  int row = timers_core_display_row(s_order, s_active_count, slot);
  if (row >= 0) {
    menu_layer_set_selected_index(s_menu, (MenuIndex){.section = SECTION_ACTIVE, .row = (uint16_t)row},
                                  MenuRowAlignCenter, false);
  }
}

// Shared by presets and the editor, so both go through the same guard and the 4-timer limit.
static int prv_start(uint32_t seconds) {
  if (!prv_guard_pass()) {
    return EDITOR_START_GUARDED;
  }
  int slot = timers_start(seconds);
  if (slot < 0) {
    APP_LOG(APP_LOG_LEVEL_INFO, "main: refused a fifth timer");
    vibes_refuse();
    return EDITOR_START_FULL;
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "main: started timer %d for %d s", slot, (int)seconds);
  prv_refresh();
  prv_select_to_timer(slot);
  return slot;
}

static void prv_select_click(MenuLayer *menu, MenuIndex *index, void *data) {
  launch_user_active("Select on the main screen");
  idle_user_active();
  if (index->section == SECTION_ACTIVE) {
    // After a start the cursor jumps onto the new timer, so the second press of a double press would
    // pause it. Pause does not arm the guard, but it respects a running one.
    if (s_guard_timer) {
      APP_LOG(APP_LOG_LEVEL_DEBUG, "main: guard ignored a pause toggle");
      return;
    }
    int slot = s_order[index->row];
    uint8_t state = timers_get(slot)->state;
    if (state == TIMER_RINGING || state == TIMER_OVERTIME) {
      alarm_window_push();
      return;
    }
    if (!timers_toggle_pause(slot)) {
      APP_LOG(APP_LOG_LEVEL_DEBUG, "main: select ignored for timer %d (%s)", slot,
              timer_state_name(timers_get(slot)->state));
    }
    prv_refresh();
    // Pausing moves the timer below the running ones; the cursor follows it.
    prv_select_to_timer(slot);
    return;
  }
  if (prv_start(settings_get()->presets_min[index->row] * 60) == EDITOR_START_FULL) {
    prv_toast_show("Max 4 timers");
  }
}

// Moving through the list counts as using the app, so a wakeup launch stays open from then on.
static void prv_selection_changed(MenuLayer *menu, MenuIndex new_index, MenuIndex old_index, void *data) {
  launch_user_active("Up/Down on the main screen");
  idle_user_active();
}

static void prv_select_long_click(MenuLayer *menu, MenuIndex *index, void *data) {
  launch_user_active("long Select on the main screen");
  idle_user_active();
  if (index->section == SECTION_ACTIVE) {
    int slot = s_order[index->row];
    if (!prv_guard_pass()) {
      return;
    }
    if (timers_reset(slot)) {
      APP_LOG(APP_LOG_LEVEL_INFO, "main: timer %d reset", slot);
      vibes_confirm();
    }
    prv_refresh();
    return;
  }
  editor_window_push(prv_start);
}

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_status_bar = status_bar_layer_create();
  layer_add_child(root, status_bar_layer_get_layer(s_status_bar));

  s_missed_alarm = timers_take_missed_alarm();
  // The menu picks its initial selection while the callbacks are set, so the active rows must
  // already be counted; otherwise the cursor starts on the first preset.
  prv_refresh();
  s_menu = menu_layer_create(
      GRect(0, STATUS_BAR_LAYER_HEIGHT, bounds.size.w, bounds.size.h - STATUS_BAR_LAYER_HEIGHT));
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks){
      .get_num_sections = prv_num_sections,
      .get_num_rows = prv_num_rows,
      .get_cell_height = prv_cell_height,
      .get_header_height = prv_header_height,
      .draw_header = prv_draw_header,
      .draw_row = prv_draw_row,
      .select_click = prv_select_click,
      .select_long_click = prv_select_long_click,
      .selection_changed = prv_selection_changed,
  });
  menu_layer_set_click_config_onto_window(s_menu, window);
  s_arrow = gpath_create(&s_arrow_info);
  layer_add_child(root, menu_layer_get_layer(s_menu));

  s_toast = text_layer_create(GRect(0, bounds.size.h - TOAST_H, bounds.size.w, TOAST_H));
  text_layer_set_font(s_toast, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD));
  text_layer_set_text_alignment(s_toast, GTextAlignmentCenter);
  layer_set_hidden(text_layer_get_layer(s_toast), true);
  layer_add_child(root, text_layer_get_layer(s_toast));

  main_window_apply_theme();
  prv_refresh();
}

static void prv_window_appear(Window *window) {
  prv_refresh();
  if (s_pending_select >= 0) {
    int slot = s_pending_select;
    s_pending_select = -1;
    prv_select_to_timer(slot);
  }
}

static void prv_window_unload(Window *window) {
  timers_set_second_ticks(false);
  if (s_toast_timer) {
    app_timer_cancel(s_toast_timer);
    s_toast_timer = NULL;
  }
  if (s_guard_timer) {
    app_timer_cancel(s_guard_timer);
    s_guard_timer = NULL;
  }
  text_layer_destroy(s_toast);
  menu_layer_destroy(s_menu);
  s_menu = NULL;
  gpath_destroy(s_arrow);
  s_arrow = NULL;
  status_bar_layer_destroy(s_status_bar);
  // The main window only unloads when Back leaves the app, so the user goes straight to the watchface.
  exit_reason_set(APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY);
}

void main_window_push(void) {
  if (!s_window) {
    s_window = window_create();
    window_set_window_handlers(s_window, (WindowHandlers){
        .load = prv_window_load,
        .appear = prv_window_appear,
        .unload = prv_window_unload,
    });
  }
  window_stack_push(s_window, true);
}

// Also called when the theme changes from the phone, so an open window recolors at once.
void main_window_apply_theme(void) {
  if (!s_menu) {
    return;
  }
  const ThemePalette *p = theme_get();
  window_set_background_color(s_window, p->bg);
  theme_apply_status_bar(s_status_bar);
  menu_layer_set_normal_colors(s_menu, p->bg, p->fg);
  menu_layer_set_highlight_colors(s_menu, p->highlight_bg, p->highlight_fg);
  theme_apply_toast(s_toast);
  layer_mark_dirty(window_get_root_layer(s_window));
}

void main_window_reload(void) {
  prv_refresh();
}

void main_window_deinit(void) {
  editor_window_deinit();
  if (s_window) {
    window_destroy(s_window);
    s_window = NULL;
  }
}
