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
      .shake_dismiss = 1,
      .last_custom_s = EDITOR_DEFAULT_S,
  };
  memcpy(s->presets_min, s_default_presets, sizeof(s_default_presets));
}

static int32_t field_default(SettingsField field) {
  Settings d;
  settings_defaults(&d);
  switch (field) {
    case SETTINGS_FIELD_ALARM_PATTERN:
      return d.alarm_pattern;
    case SETTINGS_FIELD_WARN_PATTERN:
      return d.warn_pattern;
    case SETTINGS_FIELD_WARN_LEAD:
      return d.warn_lead;
    case SETTINGS_FIELD_RING_LIMIT:
      return d.ring_limit;
    case SETTINGS_FIELD_QUIET_VIBE:
      return d.quiet_vibe;
    case SETTINGS_FIELD_SHAKE_DISMISS:
      return d.shake_dismiss;
    default:
      return d.presets_min[field - SETTINGS_FIELD_PRESET_0];
  }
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
    case SETTINGS_FIELD_SHAKE_DISMISS:
      return v == 0 || v == 1;
    default:
      return v >= 1 && v <= SETTINGS_PRESET_MAX_MIN;
  }
}

static int32_t field_get(const Settings *s, SettingsField field) {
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
    int32_t v = field_get(&stored, (SettingsField)f);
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

bool settings_apply(Settings *s, SettingsField field, const SettingsValue *value) {
  if ((unsigned)field >= SETTINGS_FIELD_COUNT) {
    return false;
  }
  int32_t v = 0;
  bool ok = false;
  if (value->kind == SETTINGS_VALUE_NUMBER) {
    v = value->number;
    ok = true;
  } else if (value->kind == SETTINGS_VALUE_TEXT) {
    ok = settings_parse_number(value->text, &v);
  }
  // An invalid value resets the field to its default rather than keeping a possibly stale one.
  if (!ok || !field_valid(field, v)) {
    v = field_default(field);
  }
  if (field_get(s, field) == v) {
    return false;
  }
  field_set(s, field, v);
  return true;
}

bool settings_set_last_custom(Settings *s, uint32_t seconds) {
  if (!last_custom_valid(seconds) || s->last_custom_s == seconds) {
    return false;
  }
  s->last_custom_s = seconds;
  return true;
}

int32_t settings_warn_lead_s(const Settings *s) {
  static const int32_t leads[WARN_LEAD_COUNT] = {0, 30, 60, 120};
  return s->warn_lead < WARN_LEAD_COUNT ? leads[s->warn_lead] : 60;
}

int32_t settings_ring_limit_s(const Settings *s) {
  static const int32_t limits[RING_LIMIT_COUNT] = {15, 30, 60, TIMER_RING_UNTIL_DISMISSED};
  return s->ring_limit < RING_LIMIT_COUNT ? limits[s->ring_limit] : 60;
}
