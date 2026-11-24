#pragma once

#include <stdbool.h>

// The caller measures both windows with app_timer and reports when they end.
#define TAPS_IGNORE_AFTER_VIBE_MS 150
#define TAPS_WINDOW_MS 700

typedef enum {
  TAPS_IGNORED,
  TAPS_FIRST,
  TAPS_DISMISS,
} TapsResult;

typedef struct {
  bool vibe_busy;
  bool armed;
} Taps;

void taps_reset(Taps *taps);
void taps_vibe_started(Taps *taps);
void taps_vibe_quiet(Taps *taps);
TapsResult taps_on_tap(Taps *taps);
bool taps_window_expired(Taps *taps);
