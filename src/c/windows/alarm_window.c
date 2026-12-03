#include "alarm_window.h"

#include "../modules/format.h"
#include "../modules/launch.h"
#include "../modules/settings.h"
#include "../modules/taps.h"
#include "../modules/theme.h"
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
static Taps s_taps;
static bool s_tap_subscribed;
static AppTimer *s_quiet_timer;
static AppTimer *s_pair_timer;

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
  const ThemePalette *p = theme_get();
  graphics_context_set_text_color(ctx, p->fg);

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

  graphics_context_set_text_color(ctx, p->secondary);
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

static void prv_cancel_timer(AppTimer **timer) {
  if (*timer) {
    app_timer_cancel(*timer);
    *timer = NULL;
  }
}

static void prv_quiet(void *data) {
  s_quiet_timer = NULL;
  taps_vibe_quiet(&s_taps);
}

// This timer matters only with TAPS_IGNORE_DURING_VIBE: then taps are ignored until a vibration
// ends plus TAPS_IGNORE_AFTER_VIBE_MS, and a newer vibration moves the end of the window. The
// firmware itself drops taps during a vibration and 500 ms after it (AGENTS.md, Technical constraints).
static void prv_vibe_started(uint32_t length_ms) {
  taps_vibe_started(&s_taps);
  prv_cancel_timer(&s_quiet_timer);
  s_quiet_timer = app_timer_register(length_ms + TAPS_IGNORE_AFTER_VIBE_MS, prv_quiet, NULL);
}

static void prv_pair_expired(void *data) {
  s_pair_timer = NULL;
  if (taps_window_expired(&s_taps)) {
    APP_LOG(APP_LOG_LEVEL_INFO, "taps: no second tap in time");
    vibes_ring_resume();
  }
}

static void prv_tap(AccelAxisType axis, int32_t direction) {
  TapsResult result = taps_on_tap(&s_taps);
  if (result == TAPS_IGNORED) {
    APP_LOG(APP_LOG_LEVEL_INFO, "taps: tap axis=%d dir=%d ignored (vibration)", (int)axis, (int)direction);
    return;
  }
  if (result == TAPS_FIRST) {
    uint32_t window_ms = taps_pair_window_ms(vibes_ring_pause());
    APP_LOG(APP_LOG_LEVEL_INFO, "taps: first tap axis=%d dir=%d, waiting %d ms for the second", (int)axis, (int)direction,
            (int)window_ms);
    prv_cancel_timer(&s_pair_timer);
    s_pair_timer = app_timer_register(window_ms, prv_pair_expired, NULL);
    return;
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "taps: %s tap axis=%d dir=%d, dismiss",
          s_taps.mode == SHAKE_DISMISS_ONE ? "one-shake" : "second", (int)axis, (int)direction);
  prv_cancel_timer(&s_pair_timer);
  prv_dismiss("shake");
  // Dismissing first stops the ring when nothing else rings; otherwise the paused cycle continues
  // for the next timer of the queue. With one shake the cycle was never paused, and this does nothing.
  vibes_ring_resume();
  vibes_confirm();
}

// Taps are listened to only while this window is on screen and shaking is enabled in the settings.
static void prv_update_taps(bool visible) {
  uint8_t mode = settings_get()->shake_dismiss;
  bool want = visible && mode != SHAKE_DISMISS_OFF;
  if (want && s_tap_subscribed && s_taps.mode != mode) {
    // One and two shakes switched from the phone while listening: drop a pending first tap.
    prv_cancel_timer(&s_pair_timer);
    vibes_ring_resume();
    taps_set_mode(&s_taps, mode);
  }
  if (want == s_tap_subscribed) {
    return;
  }
  s_tap_subscribed = want;
  if (want) {
    taps_reset(&s_taps);
    taps_set_mode(&s_taps, mode);
    vibes_set_start_handler(prv_vibe_started);
    accel_tap_service_subscribe(prv_tap);
  } else {
    accel_tap_service_unsubscribe();
    vibes_set_start_handler(NULL);
    prv_cancel_timer(&s_quiet_timer);
    prv_cancel_timer(&s_pair_timer);
    vibes_ring_resume();
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "taps: %s", want ? "subscribed" : "unsubscribed");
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

// +1, +5 and restart keep the user in the app, unlike a dismissal, so a wakeup launch stops
// exiting by itself.
static void prv_up(ClickRecognizerRef recognizer, void *context) {
  launch_user_active("Up on the alarm screen");
  prv_extend(TIMER_EXTEND_SHORT_S);
}

static void prv_down(ClickRecognizerRef recognizer, void *context) {
  launch_user_active("Down on the alarm screen");
  prv_extend(TIMER_EXTEND_LONG_S);
}

static void prv_long_select(ClickRecognizerRef recognizer, void *context) {
  launch_user_active("long Select on the alarm screen");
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
  alarm_window_apply_theme();
}

static void prv_window_appear(Window *window) {
  // The overtime counter changes every second.
  timers_set_second_ticks(true);
  prv_update_taps(true);
  alarm_window_reload();
}

static void prv_window_disappear(Window *window) {
  prv_update_taps(false);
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
        .disappear = prv_window_disappear,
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
  // A shake setting changed from the phone while the alarm is on screen applies at once.
  prv_update_taps(window_stack_get_top_window() == s_window);
  layer_mark_dirty(s_content);
}

// Also called when the theme changes from the phone, so an open window recolors at once.
void alarm_window_apply_theme(void) {
  if (!s_content) {
    return;
  }
  window_set_background_color(s_window, theme_get()->bg);
  theme_apply_status_bar(s_status_bar);
  layer_mark_dirty(window_get_root_layer(s_window));
}

void alarm_window_deinit(void) {
  if (s_window) {
    window_destroy(s_window);
    s_window = NULL;
  }
}
