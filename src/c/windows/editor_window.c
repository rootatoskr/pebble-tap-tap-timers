#include "editor_window.h"

#include "../modules/editor_core.h"
#include "../modules/idle.h"
#include "../modules/settings.h"
#include "../modules/theme.h"
#include "../modules/timers.h"

#define TOAST_H 32
#define TOAST_MS 1500
#define REPEAT_MS 100
#define FIELD_Y 70
#define FIELD_H 50
#define HOURS_W 56
#define TWO_DIGIT_W 56
#define COLON_W 14

static Window *s_window;
static StatusBarLayer *s_status_bar;
static Layer *s_fields;
static TextLayer *s_toast;
static AppTimer *s_toast_timer;
static Editor s_editor;
static EditorStartHandler s_on_start;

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

static void prv_draw_field(GContext *ctx, GRect box, uint8_t value, bool two_digits, bool active) {
  char text[4];
  if (two_digits) {
    text[0] = (char)('0' + value / 10);
    text[1] = (char)('0' + value % 10);
    text[2] = '\0';
  } else {
    snprintf(text, sizeof(text), "%d", value);
  }
  const ThemePalette *p = theme_get();
  if (active) {
    graphics_context_set_fill_color(ctx, p->highlight_bg);
    graphics_fill_rect(ctx, box, 4, GCornersAll);
  }
  graphics_context_set_text_color(ctx, active ? p->highlight_fg : p->fg);
  graphics_draw_text(ctx, text, fonts_get_system_font(FONT_KEY_LECO_36_BOLD_NUMBERS), GRect(box.origin.x, box.origin.y + 4, box.size.w, box.size.h),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static void prv_draw_colon(GContext *ctx, int16_t x) {
  graphics_context_set_text_color(ctx, theme_get()->fg);
  graphics_draw_text(ctx, ":", fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD), GRect(x, FIELD_Y + 6, COLON_W, 34),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static void prv_fields_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  int16_t total = HOURS_W + COLON_W + TWO_DIGIT_W + COLON_W + TWO_DIGIT_W;
  int16_t x = (b.size.w - total) / 2;
  GFont label = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  const char *labels[EDITOR_FIELD_COUNT] = {"h", "min", "sec"};
  int16_t widths[EDITOR_FIELD_COUNT] = {HOURS_W, TWO_DIGIT_W, TWO_DIGIT_W};

  const ThemePalette *p = theme_get();
  graphics_context_set_text_color(ctx, p->fg);
  graphics_draw_text(ctx, "Custom timer", fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), GRect(0, 20, b.size.w, 30),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  for (int f = 0; f < EDITOR_FIELD_COUNT; f++) {
    GRect box = GRect(x, FIELD_Y, widths[f], FIELD_H);
    prv_draw_field(ctx, box, s_editor.values[f], f != EDITOR_FIELD_HOURS, s_editor.field == f);
    graphics_context_set_text_color(ctx, p->secondary);
    graphics_draw_text(ctx, labels[f], label, GRect(x, FIELD_Y + FIELD_H, widths[f], 22), GTextOverflowModeFill,
                       GTextAlignmentCenter, NULL);
    x += widths[f];
    if (f + 1 < EDITOR_FIELD_COUNT) {
      prv_draw_colon(ctx, x);
      x += COLON_W;
    }
  }
  const char *hint = s_editor.field == EDITOR_FIELD_SECONDS ? "Select: start" : "Select: next";
  graphics_context_set_text_color(ctx, p->secondary);
  graphics_draw_text(ctx, hint, label, GRect(0, FIELD_Y + FIELD_H + 34, b.size.w, 22), GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);
}

static void prv_up(ClickRecognizerRef recognizer, void *context) {
  idle_user_active();
  editor_step(&s_editor, 1);
  layer_mark_dirty(s_fields);
}

static void prv_down(ClickRecognizerRef recognizer, void *context) {
  idle_user_active();
  editor_step(&s_editor, -1);
  layer_mark_dirty(s_fields);
}

static void prv_select(ClickRecognizerRef recognizer, void *context) {
  idle_user_active();
  EditorAction action = editor_select(&s_editor);
  layer_mark_dirty(s_fields);
  if (action == EDITOR_NEEDS_TIME) {
    prv_toast_show("Set a time");
    return;
  }
  if (action != EDITOR_START) {
    return;
  }
  uint32_t seconds = editor_seconds(&s_editor);
  int result = s_on_start(seconds);
  if (result == EDITOR_START_FULL) {
    prv_toast_show("Max 4 timers");
    return;
  }
  if (result == EDITOR_START_GUARDED) {
    return;
  }
  window_stack_remove(s_window, true);
}

static void prv_back(ClickRecognizerRef recognizer, void *context) {
  idle_user_active();
  if (editor_back(&s_editor) == EDITOR_EXIT) {
    window_stack_remove(s_window, true);
    return;
  }
  layer_mark_dirty(s_fields);
}

static void prv_click_config(void *context) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, REPEAT_MS, prv_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, REPEAT_MS, prv_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select);
  window_single_click_subscribe(BUTTON_ID_BACK, prv_back);
}

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_status_bar = status_bar_layer_create();
  layer_add_child(root, status_bar_layer_get_layer(s_status_bar));

  s_fields = layer_create(bounds);
  layer_set_update_proc(s_fields, prv_fields_update);
  layer_add_child(root, s_fields);

  s_toast = text_layer_create(GRect(0, bounds.size.h - TOAST_H, bounds.size.w, TOAST_H));
  text_layer_set_font(s_toast, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD));
  text_layer_set_text_alignment(s_toast, GTextAlignmentCenter);
  layer_set_hidden(text_layer_get_layer(s_toast), true);
  layer_add_child(root, text_layer_get_layer(s_toast));
  editor_window_apply_theme();
}

// The editor shows no countdown, so minute ticks are enough while it covers the main screen.
static void prv_window_appear(Window *window) {
  timers_set_second_ticks(false);
}

static void prv_window_unload(Window *window) {
  if (s_toast_timer) {
    app_timer_cancel(s_toast_timer);
    s_toast_timer = NULL;
  }
  text_layer_destroy(s_toast);
  layer_destroy(s_fields);
  s_fields = NULL;
  status_bar_layer_destroy(s_status_bar);
}

// Also called when the theme changes from the phone, so an open window recolors at once.
void editor_window_apply_theme(void) {
  if (!s_fields) {
    return;
  }
  window_set_background_color(s_window, theme_get()->bg);
  theme_apply_status_bar(s_status_bar);
  theme_apply_toast(s_toast);
  layer_mark_dirty(window_get_root_layer(s_window));
}

void editor_window_push(EditorStartHandler on_start) {
  s_on_start = on_start;
  // Always opens at 0:00:00, whichever preset the long Select was on.
  editor_init(&s_editor, 0);
  if (!s_window) {
    s_window = window_create();
    window_set_click_config_provider(s_window, prv_click_config);
    window_set_window_handlers(s_window, (WindowHandlers){
        .load = prv_window_load,
        .appear = prv_window_appear,
        .unload = prv_window_unload,
    });
  }
  window_stack_push(s_window, true);
}

void editor_window_deinit(void) {
  if (s_window) {
    window_destroy(s_window);
    s_window = NULL;
  }
}
