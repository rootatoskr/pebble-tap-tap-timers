#include "launch_core.h"

#include "schedule.h"

// What a wakeup launch does after the engine has handled what is due. It is asked again after
// every engine run while the launch is still automatic (no button pressed).
LaunchAction launch_decide(const Timer *timers, int count, const TimerConfig *cfg, int64_t now, int64_t stay_until,
                           uint8_t warn_mask, uint8_t ring_started_mask, bool vibration_allowed) {
  // A timer that rings, or that started ringing in this run and is already past its ring limit,
  // needs the alarm screen. Older silent overtime alone does not keep the app open.
  if (ring_started_mask || timers_core_vibrating(timers, count)) {
    return LAUNCH_SHOW_ALARM;
  }
  // Stay open when the wakeup came early (the slot search moved it back; ``stay_until`` from the
  // cookie) or when the next event is too close for a wakeup of its own. A later event, such as the
  // alarm a minute after its warning, gets a new wakeup on exit instead of keeping the app open.
  SchedTimer st[TIMERS_MAX];
  SchedEvent events[SCHED_MAX_EVENTS];
  timers_core_to_sched(timers, count, st);
  int n = sched_collect(st, count, cfg->warn_lead_s, now, events);
  int64_t horizon = now + LAUNCH_STAY_S;
  if (stay_until > horizon) {
    horizon = stay_until;
  }
  for (int i = 0; i < n; i++) {
    if (events[i].at > now && events[i].at <= horizon) {
      return LAUNCH_STAY_OPEN;
    }
  }
  if (warn_mask) {
    return vibration_allowed ? LAUNCH_WARN_AND_EXIT : LAUNCH_EXIT_SILENT;
  }
  // Nothing was due and nothing comes soon: the event was removed or the wakeup came far too
  // early. Exiting schedules the next event.
  return LAUNCH_RESCHEDULE_AND_EXIT;
}

const char *launch_action_name(LaunchAction action) {
  switch (action) {
    case LAUNCH_SHOW_ALARM:
      return "a: show alarm";
    case LAUNCH_STAY_OPEN:
      return "b: stay open";
    case LAUNCH_WARN_AND_EXIT:
      return "c: warning, exit";
    case LAUNCH_EXIT_SILENT:
      return "d: warning in Quiet Time, exit silently";
    default:
      return "e: nothing due, reschedule and exit";
  }
}
