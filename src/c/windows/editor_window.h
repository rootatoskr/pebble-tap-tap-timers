#pragma once

#include <pebble.h>

#define EDITOR_START_FULL (-1)
#define EDITOR_START_GUARDED (-2)

// Starts a timer for the given seconds; returns its slot, EDITOR_START_FULL or EDITOR_START_GUARDED.
typedef int (*EditorStartHandler)(uint32_t seconds);

void editor_window_push(EditorStartHandler on_start);
void editor_window_apply_theme(void);
void editor_window_deinit(void);
