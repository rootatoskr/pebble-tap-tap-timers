#include "ring_core.h"

#include "settings_core.h"

static RingStep make_step(uint32_t a, uint32_t b, uint32_t c, uint8_t count, uint32_t period_ms) {
  return (RingStep){.segments = {a, b, c}, .count = count, .period_ms = period_ms};
}

// One cycle of the alarm: on/off segments in ms and the time until the next cycle starts.
// Escalating grows with the time since the ring started: light pulses first, longer ones later.
RingStep ring_step(uint8_t alarm_pattern, uint32_t elapsed_ms) {
  switch (alarm_pattern) {
    case ALARM_PATTERN_SHORT:
      return make_step(200, 0, 0, 1, 1000);
    case ALARM_PATTERN_LONG:
      return make_step(800, 0, 0, 1, 1500);
    case ALARM_PATTERN_ESCALATING:
      if (elapsed_ms < RING_ESCALATE_STEP_MS) {
        return make_step(100, 0, 0, 1, 1500);
      }
      if (elapsed_ms < 2 * RING_ESCALATE_STEP_MS) {
        return make_step(250, 150, 250, 3, 1500);
      }
      return make_step(600, 200, 600, 3, 2000);
    case ALARM_PATTERN_DOUBLE:
    default:
      return make_step(150, 150, 150, 3, 1200);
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
