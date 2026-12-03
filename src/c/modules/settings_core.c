#include <string.h>

#include "editor_core.h"
#include "settings_core.h"
#include "timer_core.h"

static const uint16_t s_default_presets[SETTINGS_PRESET_COUNT] = {1, 3, 5, 10, 15, 25, 30, 60};

void settings_defaults(Settings *s) {
  *s = (Settings){
      .version = SETTINGS_VERSION,
      .alarm_pattern = ALARM_PATTERN_DOUBLE,
      .warn_pattern = WARN_PATTERN_SINGLE,
      .warn_lead = WARN_LEAD_1MIN,
      .ring_limit = RING_LIMIT_1MIN,
      .quiet_vibe = 0,
      .shake_dismiss = SHAKE_DISMISS_TWO,
      .idle_exit = IDLE_EXIT_2MIN,
      .last_custom_s = EDITOR_DEFAULT_S,
  };
  memcpy(s->presets_min, s_default_presets, sizeof(s_default_presets));
}

static bool field_valid(SettingsField field, int32_t v) {
  switch (field) {
    case SETTINGS_FIELD_ALARM_PATTERN:
      return v >= 0 && v < ALARM_PATTERN_COUNT;
    case SETTINGS_FIELD_WARN_PATTERN:
      return v >= 0 && v < WARN_PATTERN_COUNT;
    case SETTINGS_FIELD_WARN_LEAD:
      return v >= 0 && v < WARN_LEAD_COUNT;
    case SETTINGS_FIELD_RING_LIMIT:
      return v >= 0 && v < RING_LIMIT_COUNT;
    case SETTINGS_FIELD_QUIET_VIBE:
      return v == 0 || v == 1;
    case SETTINGS_FIELD_SHAKE_DISMISS:
      return v >= 0 && v < SHAKE_DISMISS_COUNT;
    case SETTINGS_FIELD_IDLE_EXIT:
      return v >= 0 && v < IDLE_EXIT_COUNT;
    default:
      return v >= 1 && v <= SETTINGS_PRESET_MAX_MIN;
  }
}

int32_t settings_field_value(const Settings *s, SettingsField field) {
  switch (field) {
    case SETTINGS_FIELD_ALARM_PATTERN:
      return s->alarm_pattern;
    case SETTINGS_FIELD_WARN_PATTERN:
      return s->warn_pattern;
    case SETTINGS_FIELD_WARN_LEAD:
      return s->warn_lead;
    case SETTINGS_FIELD_RING_LIMIT:
      return s->ring_limit;
    case SETTINGS_FIELD_QUIET_VIBE:
      return s->quiet_vibe;
    case SETTINGS_FIELD_SHAKE_DISMISS:
      return s->shake_dismiss;
    case SETTINGS_FIELD_IDLE_EXIT:
      return s->idle_exit;
    default:
      return s->presets_min[field - SETTINGS_FIELD_PRESET_0];
  }
}

static void field_set(Settings *s, SettingsField field, int32_t v) {
  switch (field) {
    case SETTINGS_FIELD_ALARM_PATTERN:
      s->alarm_pattern = (uint8_t)v;
      break;
    case SETTINGS_FIELD_WARN_PATTERN:
      s->warn_pattern = (uint8_t)v;
      break;
    case SETTINGS_FIELD_WARN_LEAD:
      s->warn_lead = (uint8_t)v;
      break;
    case SETTINGS_FIELD_RING_LIMIT:
      s->ring_limit = (uint8_t)v;
      break;
    case SETTINGS_FIELD_QUIET_VIBE:
      s->quiet_vibe = (uint8_t)v;
      break;
    case SETTINGS_FIELD_SHAKE_DISMISS:
      s->shake_dismiss = (uint8_t)v;
      break;
    case SETTINGS_FIELD_IDLE_EXIT:
      s->idle_exit = (uint8_t)v;
      break;
    default:
      s->presets_min[field - SETTINGS_FIELD_PRESET_0] = (uint16_t)v;
      break;
  }
}

static bool last_custom_valid(uint32_t seconds) {
  return seconds >= 1 && seconds <= EDITOR_MAX_S;
}

void settings_restore(Settings *s, const void *blob, int len) {
  settings_defaults(s);
  // A blob of another size or version is an unknown layout; defaults are safer than misreading it.
  if (blob == NULL || len != (int)sizeof(Settings)) {
    return;
  }
  Settings stored;
  memcpy(&stored, blob, sizeof(stored));
  if (stored.version != SETTINGS_VERSION) {
    return;
  }
  for (int f = 0; f < SETTINGS_FIELD_COUNT; f++) {
    int32_t v = settings_field_value(&stored, (SettingsField)f);
    if (field_valid((SettingsField)f, v)) {
      field_set(s, (SettingsField)f, v);
    }
  }
  if (last_custom_valid(stored.last_custom_s)) {
    s->last_custom_s = stored.last_custom_s;
  }
}

bool settings_parse_number(const char *text, int32_t *out) {
  if (text == NULL) {
    return false;
  }
  bool negative = *text == '-';
  if (negative) {
    text++;
  }
  if (*text == '\0') {
    return false;
  }
  int32_t v = 0;
  int digits = 0;
  for (; *text; text++) {
    if (*text < '0' || *text > '9' || ++digits > 9) {
      return false;
    }
    v = v * 10 + (*text - '0');
  }
  *out = negative ? -v : v;
  return true;
}

// An invalid value from the phone is ignored and the field keeps its current value; defaults only
// replace fields of a stored blob that fail validation on launch (settings_restore).
SettingsApplyResult settings_apply(Settings *s, SettingsField field, const SettingsValue *value) {
  if ((unsigned)field >= SETTINGS_FIELD_COUNT) {
    return SETTINGS_APPLY_UNKNOWN_FIELD;
  }
  int32_t v = 0;
  if (value->kind == SETTINGS_VALUE_NUMBER) {
    v = value->number;
  } else if (value->kind == SETTINGS_VALUE_TEXT) {
    if (!settings_parse_number(value->text, &v)) {
      return SETTINGS_APPLY_NOT_A_NUMBER;
    }
  } else {
    return SETTINGS_APPLY_WRONG_TYPE;
  }
  if (!field_valid(field, v)) {
    return SETTINGS_APPLY_OUT_OF_RANGE;
  }
  if (settings_field_value(s, field) == v) {
    return SETTINGS_APPLY_UNCHANGED;
  }
  field_set(s, field, v);
  return SETTINGS_APPLY_CHANGED;
}

const char *settings_apply_result_name(SettingsApplyResult result) {
  switch (result) {
    case SETTINGS_APPLY_UNCHANGED:
      return "unchanged";
    case SETTINGS_APPLY_CHANGED:
      return "changed";
    case SETTINGS_APPLY_OUT_OF_RANGE:
      return "out of range";
    case SETTINGS_APPLY_NOT_A_NUMBER:
      return "not a number";
    case SETTINGS_APPLY_WRONG_TYPE:
      return "wrong type";
    default:
      return "unknown field";
  }
}

int32_t settings_warn_lead_s(const Settings *s) {
  static const int32_t leads[WARN_LEAD_COUNT] = {0, 30, 60, 120};
  return s->warn_lead < WARN_LEAD_COUNT ? leads[s->warn_lead] : 60;
}

int32_t settings_ring_limit_s(const Settings *s) {
  static const int32_t limits[RING_LIMIT_COUNT] = {15, 30, 60, TIMER_RING_UNTIL_DISMISSED};
  return s->ring_limit < RING_LIMIT_COUNT ? limits[s->ring_limit] : 60;
}
