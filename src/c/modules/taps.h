#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "settings_core.h"

// The caller measures both windows with app_timer and reports when they end.
#define TAPS_IGNORE_AFTER_VIBE_MS 150
#define TAPS_WINDOW_MS 700

// The firmware already drops tap events while the motor runs and for 500 ms after it stops
// (PebbleOS pebble/services/accel_manager/service.c, prv_shake_caused_by_vibe and
// ACCEL_VIBE_SHAKE_HOLDOFF_MS). On the Pebble Time 2 no tap reached the app during a vibration:
// none lying still (screenshots/dev/watch-logs/item1.log, item1-escalating.log) and none from
// 10 hand shakes during escalating (shake-escalating.log). So the app filter is redundant and off;
// set to true to ignore taps during a vibration and TAPS_IGNORE_AFTER_VIBE_MS after it again.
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
  // A ShakeDismiss value: off, two taps (the default) or one tap.
  uint8_t mode;
} Taps;

void taps_reset(Taps *taps);
void taps_set_mode(Taps *taps, uint8_t mode);
void taps_vibe_started(Taps *taps);
void taps_vibe_quiet(Taps *taps);
TapsResult taps_on_tap(Taps *taps);
bool taps_window_expired(Taps *taps);
uint32_t taps_pair_window_ms(bool cut_pulse);
bool taps_in_pair_window(bool cut_pulse, uint32_t ms_since_first);
