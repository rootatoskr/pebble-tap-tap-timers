# Changelog

## 1.4.0 – 2026-12-05

- New launcher and store icon: a single stopwatch.

## 1.3.0 – 2026-12-03

- Dark theme: the settings page has a new Theme choice, Light (the default, the look so far) or Dark. Dark shows white text on black in every screen, with the selected row, the active editor field and messages in white, hints in light gray and a dark gray status bar. A change applies at once, also to an open editor or alarm screen.

## 1.2.0 – 2026-12-03

- Exit when no timers: with no timer running, paused, ringing or overtime and no button pressed for a while, the app returns to the watchface by itself. The setting offers Off, 1 min, 2 min (the default) and 5 min; any button on the main screen or in the editor starts the wait again. Earlier settings get 2 min and keep everything else.

## 1.1.0 – 2026-11-30

- No "Custom" row any more: a long Select on any preset opens the time editor at 0:00:00. A short Select on a preset still starts it, and a long Select on a timer still resets it.
- Shake to dismiss has three choices: Off, One shake (the first shake dismisses at once) and Two shakes (as before, the default). The settings page shows them as a list; earlier settings keep their meaning.
- After starting a timer, the main screen always scrolls to the new timer: also for the first timer, and for a timer started from the editor.

## 1.0.0 – 2026-11-29

- Main screen: clock at the top, up to 4 timers started from 8 presets, each showing the remaining time and the end time (12h or 24h, as set on the watch). Select pauses and resumes a timer, a long Select resets it. Running timers are sorted by end time, paused ones follow. A fifth timer is refused with "Max 4 timers". A notice appears when an alarm may have been missed while the app was closed. Timers survive closing the app.
- Stopwatch icon in the launcher.
- Custom time editor: Select (short or long) on "Custom" opens H:MM:SS fields (up to 23:59:59). Up/Down change the value (hold to repeat), Select moves to the next field and starts the timer on the last one, Back goes to the previous field or leaves. It opens with the last custom time.
- Settings page in the Pebble app: alarm pattern, warning pattern, warning before the end, ring duration without reaction, vibration during Quiet Time, shake to dismiss, and the 8 presets in minutes. The page shows the settings the watch has; changes reach the watch at once, and settings survive restarts.
- Alarm: when a timer ends, the alarm screen opens over any screen and the watch vibrates with the chosen pattern (short, long, double or escalating), with the backlight on for at most the first minute. After the chosen ring duration it falls silent and counts the overtime "+m:ss". Select dismisses, Up adds 1 min, Down adds 5 min, a long Select restarts the timer, Back dismisses as well and, on the last alarm, returns to the watchface. When several timers ring, "+N more" shows the queue. The pre-end warning pulses once (or twice) and vibration respects Quiet Time unless allowed in the settings.
- Shake to dismiss: two quick taps on the watch dismiss the alarm on the alarm screen, confirmed by a short pulse. The first tap pauses the vibration for a moment; without a second tap it rings on. The watch itself ignores taps while it vibrates and for half a second after, so every alarm pattern has a pause of 1.3 s after each pulse, and a shake works in that pause. Can be turned off in the settings; on other screens taps do nothing.
- Timers work with the app closed: the watch opens the app for the warning (one pulse, then back to the watchface) and for the alarm (the alarm screen; after dismissing the last alarm it returns to the watchface). Pressing Up, Down or other buttons keeps the app open as usual.
