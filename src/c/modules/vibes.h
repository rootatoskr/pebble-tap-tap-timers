#pragma once

#include <pebble.h>

void vibes_ring_update(bool any_ringing, bool new_ring);
void vibes_warning(void);
void vibes_confirm(void);
void vibes_refuse(void);
void vibes_deinit(void);
