# CCDigitalRainScreenSaver

A Windows screen saver that recreates the famous "digital rain" known from the film *The Matrix* –
falling columns of (mirrored) half-width katakana and digits with bright leading characters
and fading trails. Written in C++ with Direct2D / DirectWrite, no runtime dependencies.

![CCDigitalRainScreenSaver](docs/screenshot.png)

![Large message](docs/screenshot_large.png)

## Features

- Film-style digital rain: mirrored katakana, digits and symbols, white-hot leading characters,
  fading trails, randomly changing characters, drops with different speeds and brightness
- **Visual effects** (all enabled by default, each can be switched off): glow around bright
  characters (adjustable), color gradient from almost white to dark green, afterglow of passed
  trails, bold characters, depth with two background layers, glints, film grain and smooth motion
  of the leading characters; characters change mostly in the bright part of the trails
- **Color**: 9 presets (digital green, classic green, cyan, blue, red, amber, purple, pink, white)
  or any custom color
- **Speed**, **density**, **trail length**, **character size** and **character change rate** adjustable
- **Character sets**: classic (katakana + digits), katakana only, Latin letters + digits, binary, hexadecimal
- **Monitors**: all monitors, primary monitor only, or one selected monitor (the others stay black);
  every monitor gets its own animation, per-monitor DPI aware
- **Falling messages**: up to 10 texts with up to 80 characters each. They appear at random times
  in random columns, written top to bottom by a falling drop. Texts longer than the screen height are
  word-wrapped into further columns.
- **Large messages**: up to 10 further texts that are written across the whole screen – the rain
  characters inside the letters light up while the rest of the rain is dimmed, with fade in / fade out
- Both lists come with film-themed templates that can be edited; every text can be switched
  on or off individually, and the **Templates** button restores the templates
- Resolution-independent: speed and character size look the same on Full HD and 4K
- Settings dialog in English, German, French, Spanish, Italian, Portuguese, Dutch, Polish and
  Russian – automatically in the system language or selectable in the dialog – with tool tips
  for all options (the texts shown by the screen saver itself are not translated)
- Preview in the Windows "Screen Saver Settings" dialog, "Test" button in the settings
- Hardware-accelerated rendering with automatic software fallback; on slow systems (e.g. without
  graphics acceleration) switching off "Depth" and "Glow" reduces the load considerably

## Requirements

- Windows 7 SP1 or later (Windows 10 / 11 recommended), x64 or x86
- For the katakana character sets a Japanese font is used if available (MS Gothic, Yu Gothic UI,
  Meiryo UI …). Windows 10/11 include Yu Gothic UI by default; otherwise DirectWrite's font
  fallback is used.

## Installation

1. Copy `CCDigitalRainScreenSaver.scr` (from `x64` in the release ZIP – or `x86` on 32-bit Windows) to a
   permanent location, e.g. `C:\Windows\System32` (admin rights required) or any folder of your choice.
2. Right-click the file and choose **Install**. The Windows screen saver settings open with
   CCDigitalRainScreenSaver selected.

Alternatively run `install.cmd` as administrator – it copies the matching build to
`%SystemRoot%\System32` and opens the screen saver settings.

To uninstall, select another screen saver and delete the `.scr` file (or run `uninstall.cmd`
as administrator). The settings are stored in
`HKEY_CURRENT_USER\Software\CITRO Computer\CCDigitalRainScreenSaver` and can be deleted as well.

## Settings

Open the settings via **Screen Saver Settings → Settings…**, by right-clicking the `.scr` file and
choosing **Configure**, or by starting the `.scr` without parameters.

| Setting | Description |
|---|---|
| Color | Preset or custom color ("Pick..."). The bar below shows the current color. |
| Characters | Character set of the rain |
| Mirrored characters | Mirrors the katakana as in the film (messages are never mirrored) |
| Bright leading characters | Leading character of each drop is almost white |
| Bold characters | Bolder and slightly larger characters |
| Character size | Character height in pixels on a 1080-line screen; scales with the resolution |
| Glow | Soft glow around bright characters, 0 = off |
| Speed | Falling speed, 1–20 on an exponential scale (1 = one screen height in about 25 s, 20 = one per second) |
| Density | How many columns are active at the same time |
| Trail length | Length of the fading trail |
| Char. changes | How often characters change randomly (0 = never) |
| Effects | Color gradient, afterglow, depth (3 layers), glints, film grain, smooth motion – each can be switched off |
| Display | All monitors / primary monitor only / one specific monitor |
| Language | Language of the settings dialog: automatic (system language) or one of 9 languages |
| Falling messages | Enable, frequency (0.5 to 120 messages per minute and monitor), 10 texts, each with its own on/off check box, "Templates" |
| Large messages | Enable, frequency (0.2 to 12 per minute and monitor), duration (2–30 s), 10 texts with on/off check boxes, "Templates" |

Falling and large messages are enabled by default. Hover over an option to see a tool tip.

**Defaults** resets all options except the message texts, their check boxes and the language. **Test** starts the screen saver with
the current (not yet saved) settings.

## Command line

| Parameter | Meaning |
|---|---|
| `/s` | Run the screen saver full screen |
| `/c` or `/c:<hwnd>` | Show the settings dialog |
| `/p <hwnd>` | Preview inside the given window (used by Windows) |
| *(none)* | Show the settings dialog |

## Building

### Visual Studio / CMake (Windows)

```cmd
cmake -S . -B build -A x64
cmake --build build --config Release
```

Use `-A Win32` for a 32-bit build. The result is `build\Release\CCDigitalRainScreenSaver.scr`.

### MinGW-w64 (Linux cross build)

```sh
./build_mingw.sh
```

Creates `bin/x64/CCDigitalRainScreenSaver.scr` and `bin/x86/CCDigitalRainScreenSaver.scr`
(statically linked, no DLLs required).

## Project structure

```
src/main.cpp            command line handling (/s, /c, /p)
src/saver.cpp           full-screen windows per monitor, preview, frame loop, exit handling
src/matrix_view.cpp     simulation and Direct2D rendering of the digital rain
src/settings.cpp        settings (registry)
src/config_dialog.cpp   settings dialog (tool tips, language switching)
src/i18n.cpp            dialog translations (tables in i18n_table.inc, generated)
src/CCDigitalRainScreenSaver.rc   dialog, version info, icon, manifest
tools/make_icon.py      generates the icon
tools/gen_i18n.py       translations of the settings dialog -> src/i18n_ids.inc, src/i18n_table.inc
```

## License

Copyright (c) 2026 Markus Debus

Licensed under the GNU General Public License v3.0 or later (`GPL-3.0-or-later`) with an
additional attribution term according to section 7(b) – see [LICENSE](LICENSE) and [NOTICE](NOTICE).

"The Matrix" is a trademark of Warner Bros. Entertainment Inc. This project is not affiliated with
or endorsed by Warner Bros.
