#include "taps.h"

void taps_reset(Taps *taps) {
  *taps = (Taps){0};
}

void taps_vibe_started(Taps *taps, int64_t now_ms, uint32_t duration_ms) {
  int64_t until = now_ms + duration_ms;
  if (until > taps->vibe_busy_until_ms) {
    taps->vibe_busy_until_ms = until;
  }
}

TapsResult taps_on_tap(Taps *taps, int64_t now_ms) {
  // The motor itself produces taps. Ignoring them must not clear an armed first tap.
  if (now_ms < taps->vibe_busy_until_ms + TAPS_IGNORE_AFTER_VIBE_MS) {
    return TAPS_IGNORED;
  }
  // The window is half-open [first, first + 700 ms): at exactly 700 ms the expiry timer resumes the
  // vibration cycle, so a tap at that moment must start a new pair, matching taps_expire().
  if (taps->armed && now_ms - taps->first_tap_ms < TAPS_WINDOW_MS) {
    taps->armed = false;
    return TAPS_DISMISS;
  }
  taps->armed = true;
  taps->first_tap_ms = now_ms;
  return TAPS_FIRST;
}

bool taps_expire(Taps *taps, int64_t now_ms) {
  if (taps->armed && now_ms - taps->first_tap_ms >= TAPS_WINDOW_MS) {
    taps->armed = false;
    return true;
  }
  return false;
}
