#pragma once

#include <pebble.h>

// Gets the length in ms of every vibration that starts, so taps can be ignored during it when
// TAPS_IGNORE_DURING_VIBE is on.
typedef void (*VibesStartHandler)(uint32_t length_ms);

void vibes_set_start_handler(VibesStartHandler handler);
void vibes_ring_update(bool any_ringing, bool new_ring);
// Returns whether it stopped a ring pulse that was playing.
bool vibes_ring_pause(void);
void vibes_ring_resume(void);
void vibes_warning(void);
void vibes_confirm(void);
void vibes_refuse(void);
void vibes_deinit(void);
