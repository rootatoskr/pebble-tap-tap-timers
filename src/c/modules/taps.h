#pragma once

#include <stdbool.h>

// The caller measures both windows with app_timer and reports when they end.
#define TAPS_IGNORE_AFTER_VIBE_MS 150
#define TAPS_WINDOW_MS 700

// Measured on the Pebble Time 2: lying still on a table, the motor produced no accel_tap event on
// any alarm pattern, including 22 cycles of escalating {600, 200, 600}
// (screenshots/dev/watch-logs/item1.log, item1-escalating.log). So taps during a vibration count;
// the two-tap rule alone guards against stray taps. Set to true to ignore taps during a vibration
// and for TAPS_IGNORE_AFTER_VIBE_MS after it again.
#define TAPS_IGNORE_DURING_VIBE false

typedef enum {
  TAPS_IGNORED,
  TAPS_FIRST,
  TAPS_DISMISS,
} TapsResult;

typedef struct {
  bool vibe_busy;
  bool armed;
  bool ignore_during_vibe;
} Taps;

void taps_reset(Taps *taps);
void taps_vibe_started(Taps *taps);
void taps_vibe_quiet(Taps *taps);
TapsResult taps_on_tap(Taps *taps);
bool taps_window_expired(Taps *taps);
