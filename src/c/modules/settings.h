#pragma once

#include <pebble.h>

#include "settings_core.h"

typedef void (*SettingsChangeHandler)(void);

void settings_init(void);
void settings_deinit(void);
const Settings *settings_get(void);
void settings_set_change_handler(SettingsChangeHandler handler);
void settings_remember_custom(uint32_t seconds);
