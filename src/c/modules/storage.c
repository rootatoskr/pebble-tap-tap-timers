#include "storage.h"

void storage_init(void) {
  int32_t version = persist_exists(STORAGE_KEY_SCHEMA) ? persist_read_int(STORAGE_KEY_SCHEMA) : 0;
  APP_LOG(APP_LOG_LEVEL_INFO, "storage: schema=%d, current=%d", (int)version, STORAGE_SCHEMA_VERSION);
  // Schema 1 is the first one, so there is nothing to migrate yet. Future migrations go here in the
  // safe order: write new keys, then the schema number, then delete old keys.
  if (version != STORAGE_SCHEMA_VERSION) {
    persist_write_int(STORAGE_KEY_SCHEMA, STORAGE_SCHEMA_VERSION);
  }
}

void storage_load_settings(Settings *settings) {
  Settings blob;
  int len = persist_read_data(STORAGE_KEY_SETTINGS, &blob, sizeof(blob));
  settings_restore(settings, len > 0 ? &blob : NULL, len);
  APP_LOG(APP_LOG_LEVEL_INFO, "storage: settings blob read=%d bytes", len);
}

void storage_save_settings(const Settings *settings) {
  int written = persist_write_data(STORAGE_KEY_SETTINGS, settings, sizeof(Settings));
  if (written < 0) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "storage: settings write failed: %d", written);
  }
}

void storage_load_timers(Timer *timers, int count) {
  uint8_t blob[sizeof(Timer) * TIMERS_MAX];
  int len = persist_read_data(STORAGE_KEY_TIMERS, blob, sizeof(blob));
  timers_core_restore(timers, count, len > 0 ? blob : NULL, len);
  APP_LOG(APP_LOG_LEVEL_INFO, "storage: timers blob read=%d bytes", len);
}

void storage_save_timers(const Timer *timers, int count) {
  int written = persist_write_data(STORAGE_KEY_TIMERS, timers, sizeof(Timer) * (size_t)count);
  if (written < 0) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "storage: timers write failed: %d", written);
  }
}

int32_t storage_load_wakeup_id(void) {
  return persist_exists(STORAGE_KEY_WAKEUP_ID) ? persist_read_int(STORAGE_KEY_WAKEUP_ID) : SCHED_NO_WAKEUP;
}

void storage_save_wakeup_id(int32_t id) {
  persist_write_int(STORAGE_KEY_WAKEUP_ID, id);
}

bool storage_load_missed_alarm(void) {
  return persist_read_bool(STORAGE_KEY_MISSED_ALARM);
}

void storage_save_missed_alarm(bool missed) {
  persist_write_bool(STORAGE_KEY_MISSED_ALARM, missed);
}
