# Changelog

## 1.4.1 – 2026-12-18

- The monitor now goes into standby when the display timeout of the power plan expires: the screen saver
  swallowed the Windows request to switch the monitor off (SC_MONITORPOWER), so the monitor stayed on forever
- While the monitor is off, the screen saver pauses (no drawing) instead of rendering in the dark

## 1.4.0 – 2026-12-15

New look, closer to the film (all effects enabled by default, each can be switched off):

- Glow around bright characters, adjustable ("Glow" 0–10)
- Color gradient: trails fade from almost white through bright green to dark, slightly cooler green
- Afterglow: characters keep glowing faintly after a trail has passed, the screen is never empty
- Bold, slightly larger characters
- Depth: two background layers with smaller, slower and darker characters
- Glints: single characters flash up briefly
- Film grain: fine moving noise over the picture
- Smooth motion: the leading character fades from row to row
- Characters change mostly near the leading character and in the bright part of the trail
- The screen starts with rain already in progress instead of an empty screen
- New "Effects" group in the settings dialog (translated, with tool tips)
- Rendering uses a single glyph atlas per layer, so Direct2D can batch the draw calls

## 1.3.0 – 2026-12-15

- Settings dialog translated into German, French, Spanish, Italian, Portuguese, Dutch, Polish and
  Russian; follows the system language or can be selected in the dialog (new "Language" option)
- Tool tips for all options of the settings dialog
- Falling and large messages are now enabled by default
- Settings dialog layout: wider color selection, color swatch next to the "Pick..." button

## 1.2.0 – 2026-12-15

- Renamed from CCMatrixScreenSaver to CCDigitalRainScreenSaver
- Color preset "Matrix green" is now "Digital green", character set "Matrix" is now "Classic"
- Copyright: Markus Debus

## 1.1.0 – 2026-12-15

- New: large messages – up to 10 texts written across the whole screen with highlighted rain
  characters (frequency and duration adjustable)
- New: film-themed templates for falling and large messages, "Templates" button per list
- New: every message can be switched on or off individually
- Speed: 20 levels on an exponential scale, much slower settings possible (level 1 = one screen
  height in about 25 seconds)
- Message frequency: 20 levels from 0.5 to 120 messages per minute, shown as messages per minute
- Settings dialog with three columns (appearance / falling messages / large messages)

## 1.0.0 – 2026-12-15

First release.

- Film-style digital rain (mirrored half-width katakana, digits, symbols) rendered with Direct2D
- Settings: color presets and custom color, character set, mirrored characters, bright leading
  characters, character size, speed, density, trail length, character change rate
- Monitor selection: all monitors, primary only, or one specific monitor
- Up to 10 custom messages (max. 80 characters each) that appear randomly in the rain
- Preview mode, test button, per-monitor DPI awareness, software rendering fallback
