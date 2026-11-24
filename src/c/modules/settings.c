#include "settings.h"

#include "storage.h"

// Largest value the phone may send for one key: a 4-byte integer or a short numeric string.
#define SETTINGS_MAX_VALUE_SIZE 8
#define SETTINGS_OUTBOX_SIZE 64

static Settings s_settings;
static SettingsChangeHandler s_change_handler;

static bool prv_field_for_key(uint32_t key, SettingsField *out) {
  // Same order as the SettingsField enum.
  const uint32_t keys[] = {
      MESSAGE_KEY_ALARM_PATTERN,
      MESSAGE_KEY_WARN_PATTERN,
      MESSAGE_KEY_WARN_LEAD,
      MESSAGE_KEY_RING_LIMIT,
      MESSAGE_KEY_QUIET_VIBE,
      MESSAGE_KEY_SHAKE_DISMISS,
  };
  for (unsigned i = 0; i < ARRAY_LENGTH(keys); i++) {
    if (key == keys[i]) {
      *out = (SettingsField)i;
      return true;
    }
  }
  if (key >= MESSAGE_KEY_PRESETS && key < MESSAGE_KEY_PRESETS + SETTINGS_PRESET_COUNT) {
    *out = (SettingsField)(SETTINGS_FIELD_PRESET_0 + (key - MESSAGE_KEY_PRESETS));
    return true;
  }
  return false;
}

static SettingsValue prv_value(const Tuple *t) {
  SettingsValue v = {.kind = SETTINGS_VALUE_OTHER};
  if (t->type == TUPLE_INT) {
    v.kind = SETTINGS_VALUE_NUMBER;
    if (t->length == 1) {
      v.number = t->value->int8;
    } else if (t->length == 2) {
      v.number = t->value->int16;
    } else if (t->length == 4) {
      v.number = t->value->int32;
    } else {
      v.kind = SETTINGS_VALUE_OTHER;
    }
  } else if (t->type == TUPLE_UINT) {
    v.kind = SETTINGS_VALUE_NUMBER;
    if (t->length == 1) {
      v.number = t->value->uint8;
    } else if (t->length == 2) {
      v.number = t->value->uint16;
    } else if (t->length == 4 && t->value->uint32 <= INT32_MAX) {
      v.number = (int32_t)t->value->uint32;
    } else {
      v.kind = SETTINGS_VALUE_OTHER;
    }
  } else if (t->type == TUPLE_CSTRING) {
    v.kind = SETTINGS_VALUE_TEXT;
    v.text = t->value->cstring;
  }
  return v;
}

static void prv_inbox_received(DictionaryIterator *iter, void *context) {
  bool changed = false;
  for (Tuple *t = dict_read_first(iter); t; t = dict_read_next(iter)) {
    SettingsField field;
    if (!prv_field_for_key(t->key, &field)) {
      APP_LOG(APP_LOG_LEVEL_WARNING, "settings: unknown key %d ignored", (int)t->key);
      continue;
    }
    SettingsValue value = prv_value(t);
    SettingsApplyResult result = settings_apply(&s_settings, field, &value);
    if (result == SETTINGS_APPLY_CHANGED || result == SETTINGS_APPLY_UNCHANGED) {
      APP_LOG(APP_LOG_LEVEL_INFO, "settings: key=%d field=%d %s", (int)t->key, field,
              settings_apply_result_name(result));
    } else {
      APP_LOG(APP_LOG_LEVEL_WARNING, "settings: key=%d ignored: %s (type=%d len=%d)", (int)t->key,
              settings_apply_result_name(result), (int)t->type, (int)t->length);
    }
    changed |= result == SETTINGS_APPLY_CHANGED;
  }
  if (!changed) {
    return;
  }
  storage_save_settings(&s_settings);
  // Two lines: one APP_LOG line was cut after the seventh preset.
  APP_LOG(APP_LOG_LEVEL_INFO, "settings: saved alarm=%d warn=%d lead=%d ring=%d quiet=%d shake=%d",
          s_settings.alarm_pattern, s_settings.warn_pattern, s_settings.warn_lead, s_settings.ring_limit,
          s_settings.quiet_vibe, s_settings.shake_dismiss);
  APP_LOG(APP_LOG_LEVEL_INFO, "settings: saved presets=%d,%d,%d,%d,%d,%d,%d,%d", s_settings.presets_min[0],
          s_settings.presets_min[1], s_settings.presets_min[2], s_settings.presets_min[3], s_settings.presets_min[4],
          s_settings.presets_min[5], s_settings.presets_min[6], s_settings.presets_min[7]);
  if (s_change_handler) {
    s_change_handler();
  }
}

static void prv_inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "settings: message dropped, reason=%d", (int)reason);
}

void settings_init(void) {
  storage_load_settings(&s_settings);
  const uint32_t v = SETTINGS_MAX_VALUE_SIZE;
  uint32_t inbox = dict_calc_buffer_size(SETTINGS_FIELD_COUNT, v, v, v, v, v, v, v, v, v, v, v, v, v, v);
  app_message_register_inbox_received(prv_inbox_received);
  app_message_register_inbox_dropped(prv_inbox_dropped);
  AppMessageResult r = app_message_open(inbox, SETTINGS_OUTBOX_SIZE);
  APP_LOG(APP_LOG_LEVEL_INFO, "settings: inbox=%d bytes, open=%d, presets=%d,%d,%d,%d,%d,%d,%d,%d", (int)inbox,
          (int)r, s_settings.presets_min[0], s_settings.presets_min[1], s_settings.presets_min[2],
          s_settings.presets_min[3], s_settings.presets_min[4], s_settings.presets_min[5],
          s_settings.presets_min[6], s_settings.presets_min[7]);
}

void settings_deinit(void) {
  app_message_deregister_callbacks();
}

const Settings *settings_get(void) {
  return &s_settings;
}

void settings_set_change_handler(SettingsChangeHandler handler) {
  s_change_handler = handler;
}

void settings_remember_custom(uint32_t seconds) {
  if (settings_set_last_custom(&s_settings, seconds)) {
    storage_save_settings(&s_settings);
  }
}
