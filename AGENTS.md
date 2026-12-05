---
alwaysApply: true
---

# pebble-tap-tap-timers

Tap Tap Timers is a watchapp for Pebble Time 2 (emery): several countdown timers started from presets, with configurable vibration, a pre-end warning, shake-to-dismiss and full button control. Written in C with the Pebble SDK; the phone part is PebbleKit JS. Current version: 1.4.0, released (tag `v1.4.0`). Change history is in `CHANGELOG.md`.

Unofficial remake of Two Tap Timers by Arney: https://apps.repebble.com/two-tap-timers_c0609699094043b68b8bcfed. Written from scratch: do not copy or reproduce the original's code; its license is unknown.

Talk to the user in Ukrainian. Code, comments, variable names, UI strings, the settings page, README and commit messages are in English.

## Working rules

- Plan first: for any non-trivial task, present a plan and wait for approval, unless the user says otherwise.
- Implement every item of the approved plan. If an item is dropped or changed, say so explicitly in the report.
- In reports, separate what was verified (with evidence: test output, build output, a screenshot, a verbatim quote from the docs with its URL) from what was not. Never write "verified", "verbatim" or "working" without evidence.
- Do not install or update packages or tools (pebble-tool, SDKs, `pebble package install`, npm) without permission. The user pins the pebble-tool version.
- Do not use `pebble new-project --ai`: this file already provides the agent instructions.
- Run every emulator command yourself (`pebble install --emulator`, `pebble logs`, `emu-*`, `screenshot`, `emu-app-config`). Ask the user only for actions you physically cannot do: clicks in a browser, checks on the real watch or phone. Then start everything needed in the background, tell the user briefly what to press, wait for their "done", and read the logs yourself.

## Goal and scope

Reliable timers with vibration that can be configured. Nothing more.

Never do:
- cloud, accounts, syncing with services;
- resetting running timers by shaking or any other implicit gesture.

Not in v1, only on explicit request: App Glance, touch, timer names, interval mode (rounds), presets in seconds, Round 2. Quick Launch is a system setting of Pebble; there is nothing to code.

## Features (v1)

- Up to 4 concurrent timers. Start from a preset, or from any time set in the editor; pause, resume, reset.
- Clock at the top (StatusBarLayer).
- Each timer shows remaining time and end time, e.g. "7:32 → 17:49". The end time follows the system 12h/24h setting.
- Pre-end warning: one short pulse of 50–80 ms. Setting: off / 30 s / 1 min (default) / 2 min.
- Vibration settings (the SDK only controls pulse and pause durations, not motor strength):
  - alarm pattern: short / long / double / escalating;
  - separate warning pattern;
  - ring duration without reaction: 15 s / 30 s / 1 min / until dismissed. After it, silence, and the alarm screen shows overtime "+m:ss";
  - vibrate during Quiet Time: yes/no.
- Shaking dismisses the alarm, on the alarm screen only: `accel_tap_service`; setting "Shake to dismiss": Off / One shake (the first tap that reaches the app dismisses, no pause, no pair window) / Two shakes (the default: two taps within 700 ms). The firmware drops taps while the motor runs and for 500 ms after it stops (see Technical constraints), so a shake only works in the silent part of a ring cycle; every cycle ends with 1300 ms of silence (500 ms holdoff + 800 ms open for a shake); the app adds no filter of its own, which can be turned back on with one constant. After dismissal, a short confirmation pulse. Tap subscription only while the alarm screen is open. Threshold and windows are tuned on the real watch.
- Buttons, main screen:
  - Up/Down – select;
  - Select on a preset – start;
  - Select on an active timer – pause/resume;
  - long Select on an active timer – reset with a confirmation pulse;
  - long Select on a preset – time editor, always at 0:00:00 whichever preset it is (Up/Down change the value, Select moves to the next field); there is no "Custom" row;
  - Back – exit to the watchface via `exit_reason_set(APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY)`.
- Buttons, alarm screen:
  - Select – dismiss;
  - Up – +1 min;
  - Down – +5 min;
  - long Select – restart the same timer;
  - Back – dismiss and exit to the watchface;
  - shake – dismiss.
- The backlight is on during the alarm only while it vibrates (at most 1 min), not all the way until dismissal.
- Double-press guard of 700 ms on actions that start, reset, restart or extend a timer.
- Presets (8 of them) and all settings are edited on the settings page on the phone. The page is English only.
- Theme: Light (the default, the look from before 1.3.0) / Dark, for every window: background, text, the selected row, the editor's active field, toasts and the status bar. A change from the phone recolors every open window at once.
- Persistence: closing the app or rebooting the watch does not lose timers.
- Exit when no timers: with no active timer (running, paused, ringing or overtime) and no button pressed for the set time, the app leaves for the watchface like Back (`APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY`, `window_stack_pop_all`). Setting "Exit when no timers": Off / 1 min / 2 min (the default) / 5 min. Any button on the main screen or in the editor restarts the wait; starting a timer stops it; a change from the phone applies at once.

## Architecture

Layout follows the Modular App Architecture guide: wscript compiles every `.c` under `src/c/`, including subfolders; each module is an `.h`/`.c` pair, headers start with `#pragma once`, module data is `static`, each window is its own module with a push function, and `main.c` only initialises and deinitialises modules. The sections below describe the actual state of version 1.2.0; keep them up to date with every change of the architecture.

### Watch (`src/c/`)

- `main.c` – entry point: starts `launch`, initialises and deinitialises modules and windows (storage, settings, timers, vibes, idle, main and alarm windows) and wires the callbacks: new settings go to the engine (`timers_set_config`), the main window, the `*_apply_theme()` of all three windows and `idle_update()` at once; after every engine run warnings and the ring cycle go to `vibes`, a timer that starts ringing opens the alarm screen over any window, both windows redraw and `idle_update()` runs. The first engine run of a launch (`timers_refresh()`) comes after the callbacks are set and the main window is pushed, so a warning or an alarm due at launch reaches vibes and the alarm screen; `idle_update()` follows it. At launch the alarm screen opens only if a timer is ringing; silent overtime stays on the main screen.
- Pure modules without `pebble.h`, compiled both by the SDK build and by the host compiler for the tests in `tests/`:
  - `modules/schedule.c` – event scheduling core: collecting alarm and warning events, merging within a minute, choosing a wakeup slot, handling -3 / -4 / -7 / -8;
  - `modules/taps.c` – shake-to-dismiss logic, event-based without timestamps: by default every tap that reaches the app counts (`TAPS_IGNORE_DURING_VIBE` false: the firmware already filters taps during vibration); with it true, taps are ignored between `taps_vibe_started()` and `taps_vibe_quiet()` without clearing an armed first tap; the mode (`taps_set_mode`, a `ShakeDismiss` value, two shakes after `taps_reset`): off ignores every tap, one shake dismisses on the first tap, two shakes: a first tap arms, a second tap before `taps_window_expired()` dismisses, a tap after it starts a new pair. The caller measures the windows with `app_timer` (vibration length + 150 ms, and the pair window between taps), because `time_ms()` differences are unreliable in the emulator; `taps_pair_window_ms()` gives the pair window: 700 ms, or 1200 ms (`FIRMWARE_TAP_HOLDOFF_MS` + 700) when pausing the ring cut a playing pulse;
  - `modules/timer_core.c` – timer struct (16 bytes), state transitions (idle / running / paused / ringing / overtime), warned flag, ring queue, ring limit with a 30 min cap for "until dismissed", restore validation, display order for the main screen (timers with an end time by end time, then paused ones by remaining time) and the row of a slot in that order (`timers_core_display_row`), a new warning lead silently marking running timers already inside it as warned (the same rule as at start), and dismissing the head of the ring queue with the number of alarms left;
  - `modules/format.c` – text formatting without `snprintf`: remaining time ("m:ss" or "h:mm:ss"), clock time for 12h ("5:49 PM") and 24h ("17:49"), preset labels ("5 min");
  - `modules/editor_core.c` – custom time editor: H:MM:SS fields with wrap-around (0–23, 0–59, 0–59), maximum 23:59:59, Select moves to the next field and starts on the last one, Back moves to the previous field and exits on the first, 0:00:00 cannot start;
  - `modules/settings_core.c` – the `Settings` struct (28 bytes: version, idle_exit (0 = 2 min, the default, so a 1.1.0 blob whose byte was reserved and 0 gets it; 1 off, 2 = 1 min, 3 = 5 min), alarm_pattern, warn_pattern, warn_lead, ring_limit, quiet_vibe, shake_dismiss (0 off, 1 two shakes, 2 one shake; 0 and 1 keep the former off/on meaning, so no migration), presets_min[8], theme (uint32: 0 light, the default, 1 dark; any other stored value reads as light; until 1.1.0 this field was last_custom_s, the last custom time in seconds, so a leftover 300 or 0 gives light, and only a 1.0.x blob whose last custom timer was exactly 0:00:01 turns dark, an accepted risk)), defaults, restore with per-field validation (another size or version gives defaults), applying one received value: int or numeric string; an out-of-range, non-numeric or other-type value is ignored and the field keeps its current value (the reason is logged); a key that is not in the message keeps its value. Defaults only replace fields of the stored blob that fail validation on launch. Maps warn_lead and ring_limit to seconds for the engine;
  - `modules/launch_core.c` – what a wakeup launch does after an engine run: (a) show the alarm screen when a timer rings or started ringing in this run; (b) stay open while an event is due within 40 s (`LAUNCH_STAY_S` = 30 s minimum wakeup lead + 10 s early alarm wakeup) or before `stay_until` (launch time + cookie, for a wakeup moved early by the slot search); (c) a warning only: pulse and exit; (d) the same in Quiet Time without `quiet_vibe`: exit silently; (e) nothing due: exit, which schedules the next wakeup. Old silent overtime alone does not keep the app open;
  - `modules/idle_core.c` – the exit-when-no-timers decision: `idle_exit_ms()` gives 0 (no countdown) while any timer is not idle or the setting is off, otherwise 1, 2 or 5 minutes in ms (`IDLE_MINUTE_S`);
  - `modules/ring_core.c` – the alarm cycle: segments and period of short {200}/1500, long {800}/2100, double {150, 150, 150}/1750 and escalating ({100}/1500 for 10 s, {250, 150, 250}/1950 for the next 10 s, then {600, 200, 600}/2700, by the time since the ring started); every period is the pulse plus `RING_SILENCE_AFTER_PULSE_MS` (1300 = `FIRMWARE_TAP_HOLDOFF_MS` 500 + `RING_TAP_OPEN_MS` 800), except escalating level 1, which already has 1400 ms of silence; `ring_open_for_taps_ms()` and the firmware filter model `ring_tap_reaches_app()` are for the tests; the effective ring limit (0 = until dismissed, capped at 30 min; `timer_core` uses it), the Quiet Time rule `vibrate = any_ringing && (!quiet || quiet_vibe)`, and the backlight only while vibrating and at most 60 s.
- `modules/timers.c` – the Pebble side of the timers: holds the 4 timers, the event engine (one `app_timer` for the next state change, a tick check against absolute time, `wakeup_service_subscribe` as a safety net), cancelling own wakeups on launch, scheduling the nearest wakeup on exit, the missed-alarm flag. The event timer uses only `time(NULL)`: it waits `(at - now - 1) * 1000` ms (`sched_wait_ms`), then re-arms every 100 ms until `time(NULL) >= at`, so an event fires at most ~100 ms late. `time_ms()` is not used, because in the emulator its milliseconds were measured ~450 ms out of phase with its seconds. Ticks every minute; the window on top sets the rate in its appear (main: every second while a non-paused timer is listed; alarm: every second; editor: every minute). After every engine run it calls the event callback (the tick result and whether any timer is ringing) and the change callback; `timers_init()` does not run the engine; `timers_refresh()` is the first run, called by main.c after the callbacks and windows exist.
- `modules/launch.c` – the Pebble side of a launch: logs the launch reason, WakeupId and cookie; a wakeup launch is automatic and asks `launch_decide` after every engine run, exiting with `APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY` for (c), after 400 ms so the pulse finishes, and at once for (d) and (e). `launch_exit()` is the same exit (with its once-only guard) for `idle.c`. A dismissal (Select, Back, shake) keeps it automatic, so dismissing the last alarm exits; any other button (Up/Down/Select on the main screen, +1, +5, restart) makes it a normal launch that never exits by itself.
- `modules/idle.c` – the exit-when-no-timers countdown: one `app_timer`. `idle_update()` (after every engine run, after a settings change, once after the first engine run) starts it when `idle_exit_ms()` is not 0 and none runs or its length changed, stops it when it is 0, and leaves a running countdown of the same length alone, so the minute tick never postpones it; `idle_user_active()` restarts a running one (every button on the main screen and in the editor). When it fires it calls `launch_exit()`. Up on the first row or Down on the last row does not call the MenuLayer's `selection_changed`, so such a press does not restart the countdown. With a wakeup launch the two exits do not conflict: an automatic launch already leaves as soon as no timer is active ((d), (e), or dismissing the last alarm), before the countdown can end, and the countdown only matters once a button has made it a normal launch; both go through the same guard, so the app leaves once.
- `modules/theme.c` – every color of the app: two `ThemePalette`s (bg, fg, highlight_bg / highlight_fg for the selected row, the editor's active field and toasts, secondary for hints and labels, status_bg / status_fg) picked by `settings_get()->theme`, plus `theme_apply_status_bar()` and `theme_apply_toast()`. Light: white / black, highlight black / white, secondary black, status bar black / white (the look from before 1.3.0, checked byte for byte against screenshots of 1.2.0). Dark: black / white (21:1), highlight white / black (21:1), secondary `GColorLightGray` #AAAAAA (9.0:1), status bar `GColorDarkGray` #555555 / white (7.5:1, so it does not merge with the black window). `GColor` appears only in `theme.c/.h`; no state has a color of its own, states differ by text.
- `modules/storage.c` – persistent storage. Keys: 1 `SCHEMA` (int, current version 1), 2 `SETTINGS` (28-byte `Settings` blob, written after every message that changes something), 3 `TIMERS` (4 × 16-byte timers, 64 bytes), 4 `WAKEUP_ID` (int, -1 when none), 5 `MISSED_ALARM` (bool, set when scheduling a wakeup for a pending alarm failed; cleared after the main screen shows it).
- `modules/settings.c` – the Pebble side of settings: loads them on launch, opens AppMessage with an inbox sized by `dict_calc_buffer_size` for 17 tuples of up to 8 bytes (all 16 fields plus `REQUEST_SETTINGS`, 1 + 17 × 7 + 17 × 8 = 256 bytes) and an outbox for 16 int32 values (1 + 16 × 7 + 16 × 4 = 177 bytes), maps `MESSAGE_KEY_*` to fields through a table (`PRESETS[8]` is a key range counted from the first preset field; `IDLE_EXIT` 10015 and `THEME` 10016 come last among the message keys, so the numbers of the older keys did not move), reads int8/16/32, uint8/16/32 and C strings, saves and calls the change callback. The watch is the source of truth: it answers `REQUEST_SETTINGS` and every settings message with all 16 fields as int32.
- `modules/vibes.c` – vibrations on `app_timer`: the ring cycle from `ring_core` (the time since the ring started is summed from cycle periods, not taken from `time_ms()`; a new ring restarts the escalation and the backlight minute), warnings single {70} / double {70, 150, 70}, the reset and restart confirmation {40}, the "Max 4 timers" refusal {60, 100, 60}. One-off pulses call `vibes_cancel()` first. A start callback reports the length of every vibration (for the tap ignore window), and `vibes_ring_pause()` / `vibes_ring_resume()` hold the cycle while a shake is awaited; `vibes_ring_pause()` returns whether it stopped a pulse that was playing, known from an `app_timer` that runs for the length of every vibration. Every vibration and backlight change is logged, since the emulator cannot be felt. The Quiet Time rule applies to all of them.
- `windows/main_window.c` – StatusBarLayer with the clock and a MenuLayer with two sections: active timers (remaining time and end time) and the 8 presets. Starts, pauses, resumes and resets timers (reset with the confirmation pulse); Select on a ringing or overtime timer opens the alarm screen; an overtime row shows "+m:ss"; refuses a fifth timer with a "Max 4 timers" toast; shows "Alarm may have been missed" from the missed-alarm flag; sets `APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY` when it unloads. Select, long Select and a selection change call `idle_user_active()`. `main_window_apply_theme()` sets the window background, the status bar, the MenuLayer's normal and highlight colors and the toast from `theme`; the end-time arrow takes the row's foreground from the palette. The 700 ms double-press guard is an `app_timer` (not `time_ms()`, whose seconds and milliseconds were out of step in the emulator); while it runs, a pause toggle is ignored too. Presets come from the settings. A long Select on any preset opens the editor at 0:00:00 and passes it the shared start function, so the editor goes through the same guard and 4-timer limit. After a start or a pause toggle the cursor moves to the timer's row from `timers_core_display_row`, always without animation: an animated scroll was lost when the active section first appeared (the first timer) and when it started in appear during the transition from the editor. If the window is covered when a timer starts (the editor), the cursor moves on the next appear.
- `windows/editor_window.c` – the custom time editor on top of `editor_core`: Up/Down change the active field (holding repeats every 100 ms), "Set a time" for 0:00:00, "Max 4 timers" when full. It always opens at 0:00:00 (`editor_init(..., 0)`) and stores nothing. Every button calls `idle_user_active()`. Colors come from `theme` (active field in the highlight pair, labels and the hint in secondary); `editor_window_apply_theme()` recolors it while open.
- `windows/alarm_window.c` – the alarm screen for the oldest ringing or overtime timer: "N min timer" (or "m:ss timer") from its duration, "Time's up" while ringing and "+m:ss" (from an hour "+h:mm:ss") after it, hints "+1", "OK", "+5" next to the buttons, "+N more" when several are in the queue. Select dismisses (the next one of the queue follows; an empty queue closes the window), Up +1 min, Down +5 min, long Select restarts, Back dismisses like Select while more alarms are queued, and only Back on the last one exits with `APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY`; both use `timers_core_dismiss_head`. A 700 ms `app_timer` guard on +1, +5 and restart. Shaking dismisses like Select: `accel_tap_service` is subscribed only while this window is on top and `shake_dismiss` is not off (re-checked when the settings change; switching between one and two shakes drops a pending first tap), unsubscribed in disappear. Taps go through `taps`: every vibration still starts an `app_timer` for its length + 150 ms, used only when ignoring during vibration is turned on; with one shake the first tap dismisses with the confirmation {40} at once, without a pause; with two shakes a first tap pauses the ring cycle for the pair window from `taps_pair_window_ms()` (`app_timer`): 700 ms, or 1200 ms if the pause cut a playing pulse; a second tap before it dismisses with the confirmation {40}, otherwise the cycle resumes. The main screen and the editor never listen to taps. After a wakeup launch, dismissing the last alarm returns to the watchface through `launch.c`. Colors come from `theme` (title and time in fg, the hints and "+N more" in secondary); `alarm_window_apply_theme()` recolors it while open.

### Phone (`src/pkjs/`)

- `index.js` – PebbleKit JS events. On `ready` it migrates localStorage and sends `REQUEST_SETTINGS`; the watch answer (`appmessage`) is stored in localStorage only when it holds all fields and they are valid. `showConfiguration` opens the page with the stored settings, or the defaults with `loaded: false` when nothing came from the watch yet. `webviewclosed` sends only the changed fields (all of them when nothing is stored). One transfer at a time: a message that comes meanwhile waits and later ones are merged into it; a failed send is repeated after 1 s, at most 3 attempts (as in Spool).
- `settings_logic.js` – pure logic without Pebble or DOM: defaults, validation (the same ranges as the watch), the message with changed fields, reading the watch answer (named and numbered keys), localStorage read, write and migration (`storageVersion` 1; stored settings without `idleExit` (from 1.1.0) or `theme` (from 1.2.0) read them as 0 with the other fields kept), parsing the page result.
- `config_page.js` – the settings page as a base64 `data:` URI (the way verified in Spool on the Samsung S26; the base64 codec is written out because `btoa` is not in every PebbleKit JS runtime). English only, without dependencies: alarm pattern, warning pattern, warning lead, ring duration, vibrate in Quiet Time, shake to dismiss as a select (Off / One shake / Two shakes, values 0 / 2 / 1), exit when no timers as a select (Off / 1 min / 2 min / 5 min, values 1 / 2 / 0 / 3), theme as a select (Light / Dark, values 0 / 1), 8 presets in whole minutes 1..1439 (checked on the page; Save is blocked while one is wrong). Without the watch settings the first Save shows "Watch settings not loaded yet" and the second one sends. The page returns `pebblejs://close#` + `encodeURIComponent(JSON)`, or the emulator's `return_to`.
- Clay is not used and must not be installed.

### Settings on the watch

All settings and presets are one struct, saved with `persist_write_data` under a fixed key after every update from the phone (the pattern from the App Configuration guide). The struct must fit in 256 bytes. Fields of the stored blob that are missing or invalid fall back to defaults on launch; an invalid value in a message from the phone is ignored and the field keeps its current value.

## Event scheduling (critical)

Wakeup API limits (Wakeup guide; check the `.md` version before writing code):
- at most 8 scheduled wakeups per app; the ninth returns `E_OUT_OF_RESOURCES` (-7);
- each wakeup takes a ±1 min window in which no app on the watch can schedule another one; a clash returns `E_RANGE` (-8);
- the sources disagree on that window: `pebble.h` (h:3467–3470) describes it as ±1 min from the app's own wakeups, the Wakeup guide as ±1 min from the wakeups of all apps; stepping through slot candidates covers both cases;
- not within 30 s of now; a time in the past returns `E_INVALID_ARGUMENT` (-4); `E_INTERNAL` (-3) is also possible;
- a non-negative value is a `WakeupId`; the on-watch behaviour of `notify_if_missed` is not documented and is checked on the real watch.

Required design:
- On every launch: restore state from storage, cancel own wakeups.
- While the app is open, all events (alarms, warnings) are driven by `app_timer`, no wakeups are scheduled. In addition, every tick checks events against absolute time, so a change of system time does not break the countdown. `wakeup_service_subscribe` stays subscribed as a safety net.
- On exit: save state first, then schedule only the nearest event as a wakeup; persist its `WakeupId`.
- On launch with `APP_LAUNCH_WAKEUP`: handle every event that is due, stay open only for an event that cannot get its own wakeup in time (due within 40 s: 30 s minimum lead + the alarm wakeup 10 s early) or until the time the cookie points to, then exit, which schedules the next nearest one. A whole minute is not used: with a 1 min warning lead the alarm would always keep the app open after its warning.
- If `wakeup_schedule` returns an error, search for the nearest free earlier slot by stepping through candidates. An alarm has priority over a warning: a conflicting warning is shifted or skipped.
- All logic for picking events, merging them and choosing a slot lives in `modules/schedule.c` with host tests (`cc` + a minimal runner in `tests/`). Run the tests before every commit that touches this module. Error codes in the tests are modelled exactly as -3, -4, -7, -8.

## Storage on the watch

- The schema number is its own key; the first schema version is 1.
- Running timers are stored with their absolute end time; paused timers with their remaining time. The display is always recomputed from absolute time, never from a tick counter.
- One value is at most 256 bytes (`PERSIST_DATA_MAX_LENGTH`); the total limit is 1 MB per app on emery (Persistent Storage guide); values are small, so this is not a constraint.
- Migrations in a safe order: new keys first, then the schema number, then deleting old keys. An interrupted migration completes on the next launch.
- Write on state change, not on every tick.

## Technical constraints and verified facts

- The "→" glyph exists in the system font but renders in a fixed blue that ignores the text color (checked in the emulator), so the end-time arrow is drawn with `GPath` in the row's foreground color; do not use the glyph. The UI is in English, so no custom font for Cyrillic is needed (unlike Spool).
- Power use (Conserving Battery Life guide): second ticks only while a countdown is visible on screen, otherwise minute ticks; the Vibes API used sparingly and with short patterns; the backlight only for short periods; the accelerometer only via tap events, no sampling.
- `time_ms()` in the emulator: the milliseconds wrap to 0 while the seconds stay, and the seconds step when the milliseconds are around 420–525, so the two are ~450 ms out of phase; `time(NULL)` matches the seconds. On the Pebble Time 2 they are consistent: 20 samples 100 ms apart, the seconds step exactly when the milliseconds wrap, every difference is 100–101 ms (`local/dev/watch-logs/item9-time-ms.log`). The emulator behaviour still rules out `time_ms()` for intervals in code that is checked in the emulator: measure intervals with `app_timer` and take wall time from `time(NULL)`.
- `quiet_time_is_active()`: there is no page for it in the reference; check that it exists and its signature in `pebble.h` of the installed SDK.
- The build reports that `package.json` has no `usesPermissions`; this is expected: the app uses neither network nor location.
- A clean build (`pebble clean`) changes the resource timestamp in the `.pbw`, so a `.pbw` from the same code differs byte for byte.
- The phone is a Samsung S26 with Android. The Pebble app on Android runs PebbleKit JS in a hidden WebView. Before changing phone code, read the PebbleKit JS guide (`using-pebblekit-js.md`).
- Verified in Spool on the Samsung S26: a settings page as a data URI opens in the Pebble app. Clay has not been tested on this phone yet.
- The emulator does not test the page inside the Pebble app: `pebble emu-app-config` opens it in the computer's browser.
- Taps during vibration: PebbleOS drops them in the firmware. `pebble/services/accel_manager/service.c` (coredevices/PebbleOS, read at 333ddd7c3e): "Ignore shake/tap events while the motor is on or just after it stopped so a vibrating notification doesn't self-trigger a shake action", with `#define ACCEL_VIBE_SHAKE_HOLDOFF_MS (500)` and `prv_shake_caused_by_vibe()` returning true while `vibes_get_vibe_strength() != VIBE_STRENGTH_OFF` or `vibes_get_time_since_last_vibe_ms() < ACCEL_VIBE_SHAKE_HOLDOFF_MS`; `accel_tap_service_subscribe` gets these shake events. On the Pebble Time 2: lying still, no tap event on any pattern (`watch-logs/item1.log`, `item1-escalating.log`); 10 hand shakes during escalating level 3, 0 tap events while 32 pulses were logged (`watch-logs/shake-escalating.log`). So a shake only gets through in the part of a cycle that is more than 500 ms after the motor stopped. Open time per cycle before 1.0.0 was final: short {200}/1000 300 ms (30%), long {800}/1500 200 ms (13%), double {150,150,150}/1200 250 ms (21%), escalating 900 (60%) / 350 (23%) / 100 ms (5%), and at level 3 no shake got through. Now every cycle has 1300 ms of silence after the pulse: short {200}/1500 800 ms (53%), long {800}/2100 800 ms (38%), double /1750 800 ms (46%), escalating {100}/1500 900 ms (60%), {250,150,250}/1950 800 ms (41%), {600,200,600}/2700 800 ms (30%). After the first tap `vibes_cancel()` does not restart the holdoff (PebbleOS stamps the stop time only on an on -> off change, and the motor is already off), so the second tap gets through; in a race where the next pulse starts before the app handles the first tap, the cancel stops a running motor and restarts the holdoff, so `vibes_ring_pause()` reports the cut pulse and the pair window grows to 1200 ms, which keeps the full 700 ms after the holdoff for the second tap. The firmware version on the watch is unknown.
- Wakeups on the Pebble Time 2 came on time: the warning wakeup at the computed second, the alarm wakeup 10 s early with cookie 10, the alarm at `end_at` (`local/dev/watch-logs/item4-wakeup.log`).
- The emulator cannot check vibration feel, shake thresholds, wakeups while another app is open, or `notify_if_missed` behaviour, including how the system notification looks with `notify_if_missed = true`. In reports, mark all of these as "needs real-watch check".

## Platform and configuration

- Target platform is `emery` only (Pebble Time 2). `pebble.targetPlatforms` in `package.json` must contain only `emery`.
- This is a watchapp, not a watchface: `pebble.watchapp.watchface` must be `false`.
- The app is configurable: `pebble.capabilities` must contain `configurable`.
- `pebble.displayName` is `Tap Tap Timers`. The top-level `name` is `pebble-tap-tap-timers`, matching the repository. `author` is `rootatoskr`.
- `pebble.uuid` is new, generated by `pebble new-project`; never edit it by hand or take it from other projects.
- `version`: always major.minor.0 (see Release); the build accepts other formats, so do not rely on it.
- `pebble.messageKeys` lists every settings and preset key; an undeclared string key is not transmitted.
- Launcher icon: `resources/icon.png` (25×25, `"menuIcon": true`).

## Project structure

```
src/c/ - watch app code (C)
src/c/modules/ - modules, including the pure scheduling core
src/c/windows/ - windows
src/pkjs/ - phone code (PebbleKit JS)
resources/ - launcher icon
tests/ - host tests: C tests of the pure watch modules (outside src/c/ so they stay out of the app build) and Node tests (*.test.js) of the phone code
package.json - metadata, platforms, AppMessage keys, resources
CHANGELOG.md - version history
LICENSE - MIT
AGENTS.md, CLAUDE.md - instructions for the coding agent
store/ - final store materials (banner, icons, screenshots, description, release notes), in the repository
local/ - .pbw (local/pbw/), dev screenshots and logs (local/dev/), design originals (local/src/), not in the repository
```

## Commands

```bash
# build
pebble build
# clean the build
pebble clean
# host tests of the pure watch modules (C)
make -C tests
# tests of the phone code (Node, no packages)
node --test tests/
# install to the Time 2 emulator
pebble install --emulator emery
# open the app's settings page in the browser
pebble emu-app-config --emulator emery
# screenshot
pebble screenshot --scale 6 --no-open screenshot.png
# press a button
pebble emu-button click select
# accelerometer tap
pebble emu-tap --direction x+
# set emulator time (HH:MM:SS or Unix timestamp)
pebble emu-set-time 17:48:30
# 12h/24h time format
pebble emu-time-format --format 24h
# APP_LOG logs, until Ctrl-C
pebble logs --emulator emery
```

For help on any command, add `--help`. Do not invent options that are not in `--help`.

## Shell

In this shell `cp` and `mv` are aliased to `cp -iv` and `mv -iv` (a plain `cp` or `mv` over an existing file waits for an answer and hangs a script), and `rm` to `trash-put`. In scripts use `command cp -f` / `command mv -f`, never plain `cp`/`mv` when overwriting.

## Checks after every change

Do not stop at a successful build.

1. `pebble build` with no warnings from project code; the SDK linker warning 'ld: warning: .../build/emery/pebble-app.elf has a LOAD segment with RWX permissions' is known and accepted. Plus the host tests for the scheduling core.
2. `pebble install --emulator emery --logs` – wait for the app to start, check the logs, stop with Ctrl-C.
3. `pebble emu-app-config --emulator emery` – change presets and settings, save; check that the watch received and stored them.
4. `pebble screenshot --scale 6 --no-open screenshot.png` – look at the screenshot.
5. Starting a timer: `pebble emu-button click select` on a preset, screenshot: remaining time and "→ end time".
6. Pause and reset: `pebble emu-button click select`, then `pebble emu-button click select --duration 1000`, screenshots.
7. Editor: long Select on a preset, change fields with Up/Down/Select, screenshot.
8. Alarm: a short timer or `emu-set-time`; check the alarm screen, +1/+5 min, restart, "+m:ss" after the ring duration.
9. Shake: with Two shakes, `pebble emu-tap` twice less than 600 ms apart on the alarm screen dismisses it and one tap does not; with One shake one tap dismisses; with Off taps do nothing; on the main screen they never do anything.
10. Persistence: close the app (`pebble emu-button click back --duration 2000`), open it again – timers, pause state and settings must remain, with the correct remaining time.
11. Time format: `pebble emu-time-format --format 12h`, screenshot.

Test scenarios:
- 4 timers at once, two ending within the same minute;
- a warning that coincides with another timer's end;
- a paused timer while the app is closed;
- closing the app less than 30 s before a timer ends;
- a system time change during a countdown.

After checking, ask yourself whether the screenshot matches the task, and fix any mismatch.

Mark temporary edits for simulating failures or measuring with `HACK` on every line and remove them after the check: `grep -c HACK` over the code must give 0, and `git status` must be clean.

## Controlling the emulator

- `click` – press and release; `--duration` for a long press.
- `push` / `release` – hold / release.
- `--repeat N` and `--interval ms` – repeated presses.
- Buttons: `back`, `up`, `select`, `down`.
- `emu-tap --direction` – `x+`, `x-`, `y+`, `y-`, `z+`, `z-`. Tests logic only, not thresholds.

If the emulator behaves oddly (screenshot of another app, install hangs): `pebble kill`, then `pebble wipe`, then install again.

## Installing on the watch

Only when the user asks, by any method (`--cloudpebble`, `--phone`):

```bash
pebble install --cloudpebble
```

Do not keep `pebble logs` or `--logs` open on the real watch longer than needed: the log stream keeps Bluetooth active and drains both the watch and the phone.

## Release

- The version is in `package.json` (`version`), together with a section in `CHANGELOG.md`.
- `version` is always major.minor.0 – the patch part must stay 0; any release bumps minor or major.
- Tag `vX.Y.Z` (annotated, "Version X.Y.Z") goes on the commit the `.pbw` was built from, after the user has checked it on the real watch.
- Final store materials live in `store/`: tracked in git and public, names without a version (`banner-720x320.png`, `icon-80.png`, `icon-144.png`, `description.txt`, `release-notes.txt`, `store/screenshots/`); an update overwrites the files; `release-notes.txt` holds the notes of the current release.
- The `.pbw` goes to `local/pbw/tap-tap-timers-X.Y.Z.pbw`; working files (dev screenshots and logs in `local/dev/`, design originals in `local/src/`) live in `local/`, which is in `.gitignore`.
- Store materials: screenshots exactly 200×228 (GIF allowed), banner 720×320 PNG/JPEG, icons 80 and 144. The store description and README start with the line "Unofficial remake of Two Tap Timers by Arney."
- The user publishes manually via the Developer Dashboard (developer.repebble.com/dashboard, New Release). Only the user changes visibility (Listed / Unlisted / Hidden) in the dashboard.

## Git

- After every working step checked in the emulator, make a separate logical commit with a short English description. Commit nothing if the build or tests fail.
- A commit that changes the architecture (modules, windows, storage keys, responsibilities) also updates the Architecture section of `AGENTS.md` in the same commit.
- `AGENTS.md` and `CLAUDE.md` are tracked in the repository. Commits may add or change them, and commit messages may name them (e.g. "Update AGENTS.md").
- Apart from these two files, no mentions of Claude, Anthropic or AI assistants: not in commit messages, code, comments, README, CHANGELOG or other project files. No signatures and no trailers (Co-Authored-By or others). Do not describe any work as AI-generated.
- Author and committer are the GitHub no-reply address `rootatoskr <129084982+rootatoskr@users.noreply.github.com>`, in the repository's local config. Never use the user's personal e-mail.
- After a commit, show `git log -1 --format='%an <%ae>%n%n%B'`.
- Push only on the user's command, and never with force.

## Documentation

- Index of all pages: https://developer.repebble.com/llms.txt
- Every page has a Markdown version: replace the trailing `/` with `.md`. Read the `.md` version before using an API.
- Before using a function, check it in the reference or in `pebble.h` of the installed SDK, not from memory.

Useful sections:
- Wakeup (guide): https://developer.repebble.com/guides/events-and-services/wakeups.md
- Wakeup (API): https://developer.repebble.com/docs/c/Foundation/Wakeup.md
- Timer (app_timer): https://developer.repebble.com/docs/c/Foundation/Timer.md
- Wall Time: https://developer.repebble.com/docs/c/Foundation/Wall_Time.md
- Vibes: https://developer.repebble.com/docs/c/User_Interface/Vibes.md
- Light: https://developer.repebble.com/docs/c/User_Interface/Light.md
- Accelerometer (guide): https://developer.repebble.com/guides/events-and-services/accelerometer.md
- AccelerometerService: https://developer.repebble.com/docs/c/Foundation/Event_Service/AccelerometerService.md
- Persistent Storage: https://developer.repebble.com/guides/events-and-services/persistent-storage.md
- Storage (API): https://developer.repebble.com/docs/c/Foundation/Storage.md
- StatusBarLayer: https://developer.repebble.com/docs/c/User_Interface/Layers/StatusBarLayer.md
- Buttons: https://developer.repebble.com/guides/events-and-services/buttons.md
- App Exit Reason: https://developer.repebble.com/guides/user-interfaces/app-exit-reason.md
- App Configuration (Clay): https://developer.repebble.com/guides/user-interfaces/app-configuration.md
- App Configuration (manual setup): https://developer.repebble.com/guides/user-interfaces/app-configuration-static.md
- PebbleKit JS: https://developer.repebble.com/guides/communication/using-pebblekit-js.md
- AppMessage: https://developer.repebble.com/docs/c/Foundation/AppMessage.md
- Modular App Architecture: https://developer.repebble.com/guides/best-practices/modular-app-architecture.md
- Conserving Battery Life: https://developer.repebble.com/guides/best-practices/conserving-battery-life.md
- App Metadata: https://developer.repebble.com/guides/tools-and-resources/app-metadata.md
- pebble tool: https://developer.repebble.com/guides/tools-and-resources/pebble-tool.md
- Preparing a Submission: https://developer.repebble.com/guides/appstore-publishing/preparing-a-submission.md
- Publishing an App: https://developer.repebble.com/guides/appstore-publishing/publishing-an-app.md
