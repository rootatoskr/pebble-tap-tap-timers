#pragma once

#include <pebble.h>

// Every color the windows use; nothing outside theme.c names a GColor.
typedef struct {
  GColor bg;
  GColor fg;
  GColor highlight_bg;
  GColor highlight_fg;
  GColor secondary;
  GColor status_bg;
  GColor status_fg;
} ThemePalette;

const ThemePalette *theme_get(void);
void theme_apply_status_bar(StatusBarLayer *bar);
void theme_apply_toast(TextLayer *toast);
