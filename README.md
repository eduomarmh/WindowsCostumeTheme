# Windows Costume Theme

An animated desktop for Windows 11: a living neon wallpaper with your name, a clock, a button that clears the desktop,
and matching settings for a floating taskbar and Start menu.

![Preview](docs/preview.jpg)

## Features

- **Living artwork.** Energy ribbons flow, the crystal core pulses and light runs along the conductors.
- **Your name in neon**, written once and then kept lit while light circles its frame. Latin and Arabic names are supported.
- **Clock and date** on a glass panel, in 12 or 24 hours, with English or Arabic dates.
- **Icon button** that shows or hides the desktop icons. Files are never moved.
- **Music card**: song, artist, cover, live spectrum and controls of any player that Windows shows in its media controls.
  It appears while music plays and fades away afterwards. Drag it to any place of the desktop.
- **A living crystal**: it pulses with the music, lights up around the pointer and answers a click with a wave of energy.
  Sound is only reduced to loudness levels in memory. Nothing is recorded, stored or sent.
- **Winter mode**: falling snow that piles up on the crystal, the frames, the clock, the letters and on open windows.
  The pointer pushes it aside. Off by default.
- **Snowballs**: roll the snow above the taskbar with the mouse and it turns into balls that grow and knock each other
  away. They stand in the snow, and one dropped from above sinks in deeper the harder it lands. Lift one onto another to
  build a snowman of two or three balls; a larger ball on a smaller one, or a fourth ball, collapses into a heap. Balls
  and snowmen can stand on a heap. Take balls out of it again, or sweep through it to spread the snow.
  Click a snowman and he throws a small snowball that breaks on whatever it meets.
- **Settings window** in English and Arabic: colors, motion, glow, particles, frame rate and pause rules.
- **Several displays** of any shape, from portrait to ultrawide.
- **Easy to turn off.** Disable it or quit from the tray icon and the original wallpaper is back.

## Performance

The program is a single native executable that draws with Direct3D 11.

- The animation stops as soon as another window is active. Only the clock is refreshed, once per minute. It can also
  continue, at 30 frames per second, for as long as a part of the desktop is visible.
- Nothing is drawn while a window covers the screen, the session is locked or the display is off.
- Frames follow the refresh cycle of the display, and every motion loops without a visible restart.
- The energy saving GPU is preferred, and the process runs with reduced priority.
- Names, digits and icons are stored as distance fields, so a frame is a handful of draw calls.

## Requirements

- Windows 11, 64-bit (Windows 10 version 1703 or later should work, but is not tested)
- A GPU with Direct3D feature level 11.0

Every connected display gets its own copy, fitted to its shape and refresh rate. Displays can be added and removed while
the program is running. An option limits the wallpaper to the main display.

## Usage

Run `WindowsCostumeTheme.exe`, then click the tray icon to open the settings.

| Option | Effect |
| --- | --- |
| `--settings` | Opens the settings window at startup |
| `--preview` | Draws into a normal window and leaves the desktop alone |
| `--quit` | Closes the running instance |

The first start takes the name, the language and the time format from the Windows account. Everything can be changed in
the settings.

Settings are stored in `%LOCALAPPDATA%\WindowsCostumeTheme\settings.ini`.

### Uninstall

Turn off **Start with Windows**, quit from the tray icon, then delete the executable and the settings folder above.

## Taskbar, Start menu and notifications

Windows offers no public interface for these, so their look is applied with [Windhawk](https://windhawk.net).

1. Install Windhawk, then the mods **Windows 11 Taskbar Styler**, **Windows 11 Start Menu Styler**, **Windows 11
   Notification Center Styler**, **Windows 11 File Explorer Styler** and **Notify Enhanced
   (hover and reply)**. The last one is a modified mod: choose **Create a New Mod** in Windhawk, replace the code with
   `shell-theme/notify-enhanced-hover.wh.cpp` and compile it. Its notifications open under the pointer, leave when they
   are dragged up, and show their buttons and reply box after a right-click. They stay away during Do Not Disturb and
   while one of the games in its `quietApps` setting is in front.
2. Open the settings of each mod, switch to textual mode and paste the matching file from `shell-theme`:
   `taskbar.yaml`, `start-menu.yaml`, `notification-center.yaml`, `file-explorer.yaml` or
   `notifications.yaml`. Restart Windows once to restyle the search page.
3. In Windows Settings > Personalization > Taskbar, turn off **Widgets** and set **Show smaller app icons** to
   **Never**.

Disable a mod to get the original look back. Windows updates can change the taskbar internals; if the style breaks,
disable the mod until it is updated. Games with strict anti-cheat software may object to Windhawk, close it before
playing them.

## Building

Visual Studio 2022 with the C++ desktop workload and CMake 3.24 or later are required.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

The executable is written to `build\Release\WindowsCostumeTheme.exe`.

## Structure

| Folder | Content |
| --- | --- |
| `src/core` | Settings, strings, resources |
| `src/render` | Direct3D device, scene, text outlines and distance fields |
| `src/desktop` | Desktop integration, activity detection, tray icon |
| `src/ui` | Settings window |
| `src/app` | Program lifetime and frame scheduling |
| `shaders` | HLSL sources |
| `shell-theme` | Windhawk settings for the taskbar, the Start menu, File Explorer and notifications |
| `tools`, `tests` | Frame snapshots, unit tests, memory and desktop tests |

Project rules are listed in [CONTRIBUTING.md](CONTRIBUTING.md).

## Copyright

Developed by Omar Mahmoud Hosny, Zahran Software.

Copyright (c) 2026 Zahran Software. All rights reserved. See [LICENSE](LICENSE) and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
