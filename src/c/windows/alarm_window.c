#include "alarm_window.h"

#include "../modules/format.h"
#include "../modules/timers.h"
#include "../modules/vibes.h"

#define GUARD_MS 700
#define HINT_W 36

static Window *s_window;
static StatusBarLayer *s_status_bar;
static Layer *s_content;
static AppTimer *s_guard_timer;
static uint8_t s_queue[TIMERS_MAX];
static int s_queue_count;

static void prv_guard_release(void *data) {
  s_guard_timer = NULL;
}

// The same 700 ms guard as on the main screen, for +1, +5 and restart.
static bool prv_guard_pass(void) {
  if (s_guard_timer) {
    APP_LOG(APP_LOG_LEVEL_DEBUG, "alarm: guard ignored a press");
    return false;
  }
  s_guard_timer = app_timer_register(GUARD_MS, prv_guard_release, NULL);
  return true;
}

static void prv_load_queue(void) {
  s_queue_count = timers_core_ring_queue(timers_get(0), TIMERS_MAX, s_queue);
}

static int prv_current(void) {
  return s_queue_count > 0 ? s_queue[0] : -1;
}

static void prv_close(void) {
  if (s_window && window_stack_contains_window(s_window)) {
    window_stack_remove(s_window, true);
  }
}

static void prv_title(char *buf, size_t size, uint32_t duration_s) {
  if (duration_s % 60 == 0) {
    snprintf(buf, size, "%d min timer", (int)(duration_s / 60));
    return;
  }
  char time[12];
  fmt_duration(time, sizeof(time), (int32_t)duration_s);
  snprintf(buf, size, "%s timer", time);
}

static void prv_draw_hint(GContext *ctx, GRect b, int16_t center_y, const char *text) {
  graphics_draw_text(ctx, text, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                     GRect(b.size.w - HINT_W - 2, center_y - 12, HINT_W, 24), GTextOverflowModeFill,
                     GTextAlignmentRight, NULL);
}

static void prv_content_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  int slot = prv_current();
  if (slot < 0) {
    return;
  }
  const Timer *t = timers_get(slot);
  int16_t w = b.size.w - HINT_W - 4;
  graphics_context_set_text_color(ctx, GColorBlack);

  char title[24];
  prv_title(title, sizeof(title), t->duration_s);
  graphics_draw_text(ctx, title, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), GRect(4, 8, w, 30),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);

  if (t->state == TIMER_RINGING) {
    graphics_draw_text(ctx, "Time's up", fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GRect(4, 70, w, 36),
                       GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  } else {
    char over[16] = "+";
    fmt_duration(over + 1, sizeof(over) - 1, (int32_t)(time(NULL) - (int64_t)t->end_at));
    // A numbers-only font drew "+" from a tiny fallback glyph, so the full Bitham font is used.
    graphics_draw_text(ctx, over, fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD), GRect(4, 58, w, 50),
                       GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }

  if (s_queue_count > 1) {
    char more[24];
    snprintf(more, sizeof(more), "+%d more", s_queue_count - 1);
    graphics_draw_text(ctx, more, fonts_get_system_font(FONT_KEY_GOTHIC_18), GRect(4, 124, w, 24),
                       GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }

  prv_draw_hint(ctx, b, 24, "+1");
  prv_draw_hint(ctx, b, b.size.h / 2, "OK");
  prv_draw_hint(ctx, b, b.size.h - 24, "+5");
}

// Select and Back both dismiss the oldest timer of the queue; the next one, if any, takes over.
static int prv_dismiss(const char *how) {
  int left = timers_dismiss_head();
  APP_LOG(APP_LOG_LEVEL_INFO, "alarm: %s dismissed, %d left", how, left);
  return left;
}

static void prv_select(ClickRecognizerRef recognizer, void *context) {
  prv_dismiss("Select");
}

static void prv_extend(uint32_t seconds) {
  int slot = prv_current();
  if (slot < 0 || !prv_guard_pass()) {
    return;
  }
  if (timers_extend(slot, seconds)) {
    APP_LOG(APP_LOG_LEVEL_INFO, "alarm: timer %d extended by %d s", slot, (int)seconds);
  }
}

static void prv_up(ClickRecognizerRef recognizer, void *context) {
  prv_extend(TIMER_EXTEND_SHORT_S);
}

static void prv_down(ClickRecognizerRef recognizer, void *context) {
  prv_extend(TIMER_EXTEND_LONG_S);
}

static void prv_long_select(ClickRecognizerRef recognizer, void *context) {
  int slot = prv_current();
  if (slot < 0 || !prv_guard_pass()) {
    return;
  }
  if (timers_restart(slot)) {
    APP_LOG(APP_LOG_LEVEL_INFO, "alarm: timer %d restarted", slot);
    vibes_confirm();
  }
}

// Back on a queued alarm works like Select; only Back on the last one leaves for the watchface.
static void prv_back(ClickRecognizerRef recognizer, void *context) {
  if (prv_dismiss("Back") > 0) {
    return;
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "alarm: last alarm dismissed, leaving");
  exit_reason_set(APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY);
  window_stack_pop_all(true);
}

static void prv_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 0, prv_long_select, NULL);
  window_single_click_subscribe(BUTTON_ID_UP, prv_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, prv_down);
  window_single_click_subscribe(BUTTON_ID_BACK, prv_back);
}

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);
  s_status_bar = status_bar_layer_create();
  layer_add_child(root, status_bar_layer_get_layer(s_status_bar));
  s_content = layer_create(
      GRect(0, STATUS_BAR_LAYER_HEIGHT, bounds.size.w, bounds.size.h - STATUS_BAR_LAYER_HEIGHT));
  layer_set_update_proc(s_content, prv_content_update);
  layer_add_child(root, s_content);
}

static void prv_window_appear(Window *window) {
  // The overtime counter changes every second.
  timers_set_second_ticks(true);
  alarm_window_reload();
}

static void prv_window_unload(Window *window) {
  if (s_guard_timer) {
    app_timer_cancel(s_guard_timer);
    s_guard_timer = NULL;
  }
  layer_destroy(s_content);
  s_content = NULL;
  status_bar_layer_destroy(s_status_bar);
}

void alarm_window_push(void) {
  if (!s_window) {
    s_window = window_create();
    window_set_click_config_provider(s_window, prv_click_config);
    window_set_window_handlers(s_window, (WindowHandlers){
        .load = prv_window_load,
        .appear = prv_window_appear,
        .unload = prv_window_unload,
    });
  }
  prv_load_queue();
  if (s_queue_count == 0) {
    return;
  }
  if (window_stack_contains_window(s_window)) {
    alarm_window_reload();
    return;
  }
  window_stack_push(s_window, true);
}

// After every engine run: the next timer of the queue takes over, and an empty queue closes the
// window, which brings the main screen back.
void alarm_window_reload(void) {
  if (!s_content) {
    return;
  }
  prv_load_queue();
  if (s_queue_count == 0) {
    prv_close();
    return;
  }
  layer_mark_dirty(s_content);
}

void alarm_window_deinit(void) {
  if (s_window) {
    window_destroy(s_window);
    s_window = NULL;
  }
}
