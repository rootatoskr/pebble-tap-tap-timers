#include "taps.h"

// Event-based instead of timestamps: in the emulator the seconds and milliseconds of time_ms() are
// out of phase by about 450 ms, so differences of time_ms() values are not reliable intervals.

void taps_reset(Taps *taps) {
  *taps = (Taps){.ignore_during_vibe = TAPS_IGNORE_DURING_VIBE};
}

// The caller (re)arms one app_timer for the vibration length plus TAPS_IGNORE_AFTER_VIBE_MS and
// calls taps_vibe_quiet() when it fires, so overlapping vibrations end with a single quiet event.
void taps_vibe_started(Taps *taps) {
  taps->vibe_busy = true;
}

void taps_vibe_quiet(Taps *taps) {
  taps->vibe_busy = false;
}

TapsResult taps_on_tap(Taps *taps) {
  // Only when ignoring is on (see TAPS_IGNORE_DURING_VIBE): a tap during a vibration is dropped
  // and does not clear an armed first tap.
  if (taps->ignore_during_vibe && taps->vibe_busy) {
    return TAPS_IGNORED;
  }
  // The 700 ms window is the caller's app_timer: a tap that arrives before it fires is the
  // second tap; once it has fired, taps_window_expired() has disarmed and this tap starts a new pair.
  if (taps->armed) {
    taps->armed = false;
    return TAPS_DISMISS;
  }
  taps->armed = true;
  return TAPS_FIRST;
}

bool taps_window_expired(Taps *taps) {
  if (!taps->armed) {
    return false;
  }
  taps->armed = false;
  return true;
}
