#include "ring_core.h"

#include "settings_core.h"

static RingStep make_step(uint32_t a, uint32_t b, uint32_t c, uint8_t count, uint32_t period_ms) {
  return (RingStep){.segments = {a, b, c}, .count = count, .period_ms = period_ms};
}

// A pulse followed by RING_SILENCE_AFTER_PULSE_MS of silence, so a shake can reach the app.
static RingStep make_pulse(uint32_t a, uint32_t b, uint32_t c, uint8_t count) {
  RingStep step = make_step(a, b, c, count, 0);
  step.period_ms = ring_step_length_ms(&step) + RING_SILENCE_AFTER_PULSE_MS;
  return step;
}

// One cycle of the alarm: on/off segments in ms and the time until the next cycle starts.
// Escalating grows with the time since the ring started: light pulses first, longer ones later.
// Every cycle ends with at least RING_SILENCE_AFTER_PULSE_MS of silence: the firmware drops taps
// while the motor runs and FIRMWARE_TAP_HOLDOFF_MS after it, and a shake must find an open moment.
RingStep ring_step(uint8_t alarm_pattern, uint32_t elapsed_ms) {
  switch (alarm_pattern) {
    case ALARM_PATTERN_SHORT:
      return make_pulse(200, 0, 0, 1);
    case ALARM_PATTERN_LONG:
      return make_pulse(800, 0, 0, 1);
    case ALARM_PATTERN_ESCALATING:
      if (elapsed_ms < RING_ESCALATE_STEP_MS) {
        // {100} every 1500 ms already leaves 1400 ms of silence, more than required.
        return make_step(100, 0, 0, 1, 1500);
      }
      if (elapsed_ms < 2 * RING_ESCALATE_STEP_MS) {
        return make_pulse(250, 150, 250, 3);
      }
      return make_pulse(600, 200, 600, 3);
    case ALARM_PATTERN_DOUBLE:
    default:
      return make_pulse(150, 150, 150, 3);
  }
}

uint32_t ring_step_length_ms(const RingStep *step) {
  uint32_t total = 0;
  for (int i = 0; i < step->count; i++) {
    total += step->segments[i];
  }
  return total;
}

// "Until dismissed" (0) still stops after 30 min, so a forgotten alarm cannot drain the battery.
int32_t ring_effective_limit_s(int32_t ring_limit_s) {
  return ring_limit_s <= 0 ? RING_UNTIL_DISMISSED_CAP_S : ring_limit_s;
}

bool ring_should_vibrate(bool any_ringing, bool quiet_time, bool quiet_vibe) {
  return any_ringing && (!quiet_time || quiet_vibe);
}

// The backlight follows the vibration, and at most for the first minute of it.
bool ring_backlight_on(bool vibrating, uint32_t elapsed_ms) {
  return vibrating && elapsed_ms < RING_BACKLIGHT_MAX_MS;
}

// Time of a cycle in which a tap gets past the firmware holdoff and reaches the app.
uint32_t ring_open_for_taps_ms(const RingStep *step) {
  uint32_t closed = ring_step_length_ms(step) + FIRMWARE_TAP_HOLDOFF_MS;
  return step->period_ms > closed ? step->period_ms - closed : 0;
}

// A model of the firmware filter (prv_shake_caused_by_vibe in PebbleOS), for the tests: a tap is
// dropped while the motor runs or less than FIRMWARE_TAP_HOLDOFF_MS after it stopped.
bool ring_tap_reaches_app(bool motor_on, uint32_t ms_since_motor_stop) {
  return !motor_on && ms_since_motor_stop >= FIRMWARE_TAP_HOLDOFF_MS;
}
