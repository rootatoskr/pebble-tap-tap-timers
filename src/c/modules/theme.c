#include "theme.h"

#include "settings.h"

// Light is the look from before 1.3.0, so its secondary text stays black.
static const ThemePalette s_light = {
    .bg = {.argb = GColorWhiteARGB8},
    .fg = {.argb = GColorBlackARGB8},
    .highlight_bg = {.argb = GColorBlackARGB8},
    .highlight_fg = {.argb = GColorWhiteARGB8},
    .secondary = {.argb = GColorBlackARGB8},
    .status_bg = {.argb = GColorBlackARGB8},
    .status_fg = {.argb = GColorWhiteARGB8},
};

// A dark gray status bar, so it does not merge with the black window.
static const ThemePalette s_dark = {
    .bg = {.argb = GColorBlackARGB8},
    .fg = {.argb = GColorWhiteARGB8},
    .highlight_bg = {.argb = GColorWhiteARGB8},
    .highlight_fg = {.argb = GColorBlackARGB8},
    .secondary = {.argb = GColorLightGrayARGB8},
    .status_bg = {.argb = GColorDarkGrayARGB8},
    .status_fg = {.argb = GColorWhiteARGB8},
};

const ThemePalette *theme_get(void) {
  return settings_get()->theme == THEME_DARK ? &s_dark : &s_light;
}

void theme_apply_status_bar(StatusBarLayer *bar) {
  const ThemePalette *p = theme_get();
  status_bar_layer_set_colors(bar, p->status_bg, p->status_fg);
}

// Toasts use the highlight pair, so they stand out from the window in both themes.
void theme_apply_toast(TextLayer *toast) {
  const ThemePalette *p = theme_get();
  text_layer_set_background_color(toast, p->highlight_bg);
  text_layer_set_text_color(toast, p->highlight_fg);
}
