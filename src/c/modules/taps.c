#include "taps.h"

#include "ring_core.h"

// Event-based instead of timestamps: in the emulator the seconds and milliseconds of time_ms() are
// out of phase by about 450 ms, so differences of time_ms() values are not reliable intervals.

void taps_reset(Taps *taps) {
  *taps = (Taps){.ignore_during_vibe = TAPS_IGNORE_DURING_VIBE, .mode = SHAKE_DISMISS_TWO};
}

void taps_set_mode(Taps *taps, uint8_t mode) {
  taps->mode = mode;
  taps->armed = false;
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
  if (taps->mode == SHAKE_DISMISS_OFF) {
    return TAPS_IGNORED;
  }
  // Only when ignoring is on (see TAPS_IGNORE_DURING_VIBE): a tap during a vibration is dropped
  // and does not clear an armed first tap.
  if (taps->ignore_during_vibe && taps->vibe_busy) {
    return TAPS_IGNORED;
  }
  // One shake: the first tap that reaches the app dismisses, with no pause and no pair window.
  if (taps->mode == SHAKE_DISMISS_ONE) {
    return TAPS_DISMISS;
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

// When the first tap stopped a pulse that was playing, the firmware drops taps for
// FIRMWARE_TAP_HOLDOFF_MS after that stop, so the second tap gets the holdoff on top of the window.
uint32_t taps_pair_window_ms(bool cut_pulse) {
  return cut_pulse ? FIRMWARE_TAP_HOLDOFF_MS + TAPS_WINDOW_MS : TAPS_WINDOW_MS;
}

// Whether a second tap this long after the first still counts, as the app_timer of the window measures it.
bool taps_in_pair_window(bool cut_pulse, uint32_t ms_since_first) {
  return ms_since_first < taps_pair_window_ms(cut_pulse);
}
