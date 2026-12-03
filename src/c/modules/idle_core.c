#include "idle_core.h"

#include "settings_core.h"

// How long the app waits without button presses before it leaves for the watchface; 0 means no
// countdown: a timer is active (running, paused, ringing or overtime) or the setting is off.
uint32_t idle_exit_ms(const Timer *timers, int count, uint8_t idle_exit) {
  for (int i = 0; i < count; i++) {
    if (timers[i].state != TIMER_IDLE) {
      return 0;
    }
  }
  switch (idle_exit) {
    case IDLE_EXIT_OFF:
      return 0;
    case IDLE_EXIT_1MIN:
      return 1 * IDLE_MINUTE_S * 1000;
    case IDLE_EXIT_5MIN:
      return 5 * IDLE_MINUTE_S * 1000;
    default:
      return 2 * IDLE_MINUTE_S * 1000;
  }
}
