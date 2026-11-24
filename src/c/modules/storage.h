#pragma once

#include <pebble.h>

#include "settings_core.h"
#include "timer_core.h"

#define STORAGE_SCHEMA_VERSION 1

typedef enum {
  STORAGE_KEY_SCHEMA = 1,
  STORAGE_KEY_SETTINGS = 2,
  STORAGE_KEY_TIMERS = 3,
  STORAGE_KEY_WAKEUP_ID = 4,
  STORAGE_KEY_MISSED_ALARM = 5,
} StorageKey;

void storage_init(void);
void storage_load_settings(Settings *settings);
void storage_save_settings(const Settings *settings);
void storage_load_timers(Timer *timers, int count);
void storage_save_timers(const Timer *timers, int count);
int32_t storage_load_wakeup_id(void);
void storage_save_wakeup_id(int32_t id);
bool storage_load_missed_alarm(void);
void storage_save_missed_alarm(bool missed);
