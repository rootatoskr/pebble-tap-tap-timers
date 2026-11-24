#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TAPS_IGNORE_AFTER_VIBE_MS 150
#define TAPS_WINDOW_MS 700

typedef enum {
  TAPS_IGNORED,
  TAPS_FIRST,
  TAPS_DISMISS,
} TapsResult;

typedef struct {
  int64_t vibe_busy_until_ms;
  int64_t first_tap_ms;
  bool armed;
} Taps;

void taps_reset(Taps *taps);
void taps_vibe_started(Taps *taps, int64_t now_ms, uint32_t duration_ms);
TapsResult taps_on_tap(Taps *taps, int64_t now_ms);
bool taps_expire(Taps *taps, int64_t now_ms);
