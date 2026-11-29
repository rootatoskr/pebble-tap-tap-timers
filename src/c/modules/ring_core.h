#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RING_MAX_SEGMENTS 3
#define RING_BACKLIGHT_MAX_MS 60000
#define RING_UNTIL_DISMISSED_CAP_S 1800
#define RING_ESCALATE_STEP_MS 10000

// PebbleOS drops tap events while the motor runs and for this long after it stops
// (coredevices/PebbleOS pebble/services/accel_manager/service.c, ACCEL_VIBE_SHAKE_HOLDOFF_MS).
#define FIRMWARE_TAP_HOLDOFF_MS 500
// Part of every cycle in which a shake reaches the app, after the firmware holdoff.
#define RING_TAP_OPEN_MS 800
// Silence after the last segment of a pulse, so every cycle keeps RING_TAP_OPEN_MS open for a shake.
#define RING_SILENCE_AFTER_PULSE_MS (FIRMWARE_TAP_HOLDOFF_MS + RING_TAP_OPEN_MS)

typedef struct {
  uint32_t segments[RING_MAX_SEGMENTS];
  uint8_t count;
  uint32_t period_ms;
} RingStep;

RingStep ring_step(uint8_t alarm_pattern, uint32_t elapsed_ms);
uint32_t ring_step_length_ms(const RingStep *step);
int32_t ring_effective_limit_s(int32_t ring_limit_s);
bool ring_should_vibrate(bool any_ringing, bool quiet_time, bool quiet_vibe);
bool ring_backlight_on(bool vibrating, uint32_t elapsed_ms);
uint32_t ring_open_for_taps_ms(const RingStep *step);
bool ring_tap_reaches_app(bool motor_on, uint32_t ms_since_motor_stop);
