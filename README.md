Unofficial remake of Two Tap Timers by Arney.

# Tap Tap Timers

A Pebble watchapp for several countdown timers at once: start one from a preset or set any time, see when it ends, and get an alarm you can dismiss with a button or a shake. Written from scratch for the Pebble Time 2 (emery).

## Features

- Up to 4 timers at once, started from 8 presets or from any time up to 23:59:59 set in the editor.
- Each timer shows the remaining time and the end time; the end time follows the watch's 12h or 24h setting.
- Pause, resume and reset any timer.
- A pre-end warning pulse 30 s, 1 min or 2 min before the end, or none.
- Alarm patterns: short, long, double or escalating. After the chosen ring duration the alarm goes silent and counts the overtime.
- Dismiss the alarm with Select or by shaking the watch twice; add 1 or 5 minutes, or restart the timer.
- Timers keep running with the app closed: the watch opens the app for the warning and the alarm, then returns to the watchface.
- Quiet Time is respected unless vibration during Quiet Time is allowed.

## Buttons

Main screen:

- Up/Down: move through the timers and the presets.
- Select on a preset: start a timer.
- Select on a running timer: pause or resume it. On a ringing timer: open the alarm screen.
- Long Select on a timer: reset it.
- Long Select on a preset: open the time editor at 0:00:00 (Up/Down change the value, Select moves to the next field and starts on the last one, Back goes back).
- Back: return to the watchface.

Alarm screen:

- Select: dismiss.
- Up: +1 minute. Down: +5 minutes.
- Long Select: restart the same timer.
- Back: dismiss; on the last alarm, return to the watchface.
- Shake: dismiss, once or twice as set in the settings. The watch ignores shakes while it vibrates, so shake in the pause between pulses.

## Settings

Open the app's settings in the Pebble app on the phone:

- alarm pattern, warning pattern, warning before the end, ring duration without reaction;
- vibrate during Quiet Time;
- shake to dismiss: Off, One shake or Two shakes (the default);
- exit when no timers: Off, 1 min, 2 min (the default) or 5 min with no timer running, paused, ringing or overtime and no button pressed, then back to the watchface;
- theme: Light (the default) or Dark;
- the 8 presets, in whole minutes from 1 to 1439.

## Building

Requires the Pebble SDK and the `pebble` tool.

```sh
pebble build
pebble install --emulator emery
```

Host tests:

```sh
make -C tests
node --test tests/
```

## License

MIT, see [LICENSE](LICENSE).
