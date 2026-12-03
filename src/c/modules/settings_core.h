#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SETTINGS_VERSION 1
#define SETTINGS_PRESET_COUNT 8
#define SETTINGS_PRESET_MAX_MIN 1439

typedef enum {
  ALARM_PATTERN_SHORT,
  ALARM_PATTERN_LONG,
  ALARM_PATTERN_DOUBLE,
  ALARM_PATTERN_ESCALATING,
  ALARM_PATTERN_COUNT,
} AlarmPattern;

typedef enum {
  WARN_PATTERN_SINGLE,
  WARN_PATTERN_DOUBLE,
  WARN_PATTERN_COUNT,
} WarnPattern;

typedef enum {
  WARN_LEAD_OFF,
  WARN_LEAD_30S,
  WARN_LEAD_1MIN,
  WARN_LEAD_2MIN,
  WARN_LEAD_COUNT,
} WarnLead;

typedef enum {
  RING_LIMIT_15S,
  RING_LIMIT_30S,
  RING_LIMIT_1MIN,
  RING_LIMIT_UNTIL_DISMISSED,
  RING_LIMIT_COUNT,
} RingLimit;

// 0 and 1 keep the meaning of the former on/off setting, so stored settings need no migration.
typedef enum {
  SHAKE_DISMISS_OFF,
  SHAKE_DISMISS_TWO,
  SHAKE_DISMISS_ONE,
  SHAKE_DISMISS_COUNT,
} ShakeDismiss;

// 0 is the default, so blobs from before 1.2.0, where this byte was reserved and 0, get it.
typedef enum {
  IDLE_EXIT_2MIN,
  IDLE_EXIT_OFF,
  IDLE_EXIT_1MIN,
  IDLE_EXIT_5MIN,
  IDLE_EXIT_COUNT,
} IdleExit;

// Any other stored value reads as light: the field held the last custom time in seconds before 1.3.0.
typedef enum {
  THEME_LIGHT,
  THEME_DARK,
  THEME_COUNT,
} Theme;

typedef struct {
  uint8_t version;
  uint8_t idle_exit;
  uint8_t alarm_pattern;
  uint8_t warn_pattern;
  uint8_t warn_lead;
  uint8_t ring_limit;
  uint8_t quiet_vibe;
  uint8_t shake_dismiss;
  uint16_t presets_min[SETTINGS_PRESET_COUNT];
  // The last custom time in seconds until 1.1.0; the theme since 1.3.0, same size and place.
  uint32_t theme;
} Settings;

// Fields the phone can set; presets are consecutive, so PRESET_0 + i addresses preset i.
typedef enum {
  SETTINGS_FIELD_ALARM_PATTERN,
  SETTINGS_FIELD_WARN_PATTERN,
  SETTINGS_FIELD_WARN_LEAD,
  SETTINGS_FIELD_RING_LIMIT,
  SETTINGS_FIELD_QUIET_VIBE,
  SETTINGS_FIELD_SHAKE_DISMISS,
  SETTINGS_FIELD_IDLE_EXIT,
  SETTINGS_FIELD_THEME,
  SETTINGS_FIELD_PRESET_0,
  SETTINGS_FIELD_COUNT = SETTINGS_FIELD_PRESET_0 + SETTINGS_PRESET_COUNT,
} SettingsField;

typedef enum {
  SETTINGS_VALUE_NUMBER,
  SETTINGS_VALUE_TEXT,
  SETTINGS_VALUE_OTHER,
} SettingsValueKind;

typedef struct {
  SettingsValueKind kind;
  int32_t number;
  const char *text;
} SettingsValue;

typedef enum {
  SETTINGS_APPLY_UNCHANGED,
  SETTINGS_APPLY_CHANGED,
  SETTINGS_APPLY_OUT_OF_RANGE,
  SETTINGS_APPLY_NOT_A_NUMBER,
  SETTINGS_APPLY_WRONG_TYPE,
  SETTINGS_APPLY_UNKNOWN_FIELD,
} SettingsApplyResult;

void settings_defaults(Settings *s);
void settings_restore(Settings *s, const void *blob, int len);
bool settings_parse_number(const char *text, int32_t *out);
SettingsApplyResult settings_apply(Settings *s, SettingsField field, const SettingsValue *value);
const char *settings_apply_result_name(SettingsApplyResult result);
int32_t settings_field_value(const Settings *s, SettingsField field);
int32_t settings_warn_lead_s(const Settings *s);
int32_t settings_ring_limit_s(const Settings *s);
