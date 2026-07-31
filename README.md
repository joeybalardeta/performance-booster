# Performance Booster

A Windows game-performance optimizer in the spirit of Razer Cortex: a native
Dear ImGui desktop app that frees up background load before you play and puts
everything back afterwards.

The design goal is that **every change is reversible**, including when the app
crashes, and that nothing is touched unless the app positively recognises it as
safe.

## Features

**Boost** — one click suspends background apps, stops background services and
defers scheduled maintenance tasks, then restores all of it on Unboost, when the
game exits, or when the app closes.

- Three intensity levels: *Light* (a curated safe list), *Balanced* (all safe
  app windows), *Aggressive* (adds safe services and deferred maintenance).
- Every process, service and task is classified **Safe / Caution / Critical**.
  Only Safe items are ever auto-selected; the foreground app is never suspended.
  Anything unrecognised is left alone rather than guessed at.
- Scheduled tasks invert that default — anything not on the curated list is
  treated as Critical, because the app cannot tell harmless maintenance from a
  job something depends on.

**Crash safety** — a restore journal on disk records every live change. If the
app dies without restoring, the next launch reverses whatever was left over and
tells you what it undid. A PID-reuse guard means it will not resume the wrong
process.

**Action log** — every mutation the app makes, successful or not, is recorded
with a reason and viewable in Settings (also appended to `actions.log`).

**Game detection** — watches for a profile's trigger `.exe`, and falls back to
name-free heuristics (exclusive fullscreen, Steam's running-game signal) when no
profile matches. With auto-detect on, launching the game applies its profile and
boosts; exiting restores. Games can be individually ignored.

**Per-game CPU priority** — set High priority for the current run, or
persistently at every launch via the Image File Execution Options key.

**System tweaks** — reversible, each remembering its previous value:

| Tweak | What it does |
| --- | --- |
| Power plan | Switches to High Performance |
| Game recording (GameDVR) | Turns off the background recorder |
| Background capture | Turns off app capture |
| Toast notifications | Silences pop-ups mid-game |
| Transparency effects | Drops the desktop blur work |
| Visual effects | Sets the "best performance" profile |
| GPU scheduling (HAGS) | Hardware-accelerated GPU scheduling |
| Background task CPU reservation | Lowers `SystemResponsiveness` |
| Power throttling (EcoQoS) | Disables CPU throttling of background work |
| CPU core parking | Keeps all cores unparked |
| Game scheduling priority (MMCSS) | Raises the `Games` multimedia task profile |
| Disable Nagle's algorithm | Per-NIC, for latency-sensitive traffic |

**Profiles** — save a selection plus its tweaks and intensity, optionally bound
to a game executable so detection can apply it automatically.

**Live dashboard** — CPU, GPU, RAM and storage gauges with recent-history
sparklines, plus network throughput. GPU telemetry comes from NVML.

**Tray resident** — closing or minimising hides to the notification area so an
active boost keeps running. Exit is in the tray menu.

## Install

Grab `PerfBooster.exe` from the [Releases](../../releases) page and run it. It is
a single self-contained executable — no installer, no runtime to install.

Windows will show a SmartScreen warning because the binary is unsigned; choose
*More info → Run anyway*. It also prompts for Administrator on every launch
(see below).

Settings, profiles, the action log and the restore journal live in
`%APPDATA%\PerfBooster`.

## Why it needs Administrator

Stopping services, writing the machine-wide registry keys behind several tweaks,
switching the power plan and disabling scheduled tasks all require elevation.
The manifest requests it up front rather than failing halfway through a boost.

## Requirements

- Windows 10 or 11, 64-bit
- A Direct3D 11 capable GPU (any modern GPU; the UI itself is trivial)
- An NVIDIA GPU is optional — without one the GPU card reports unavailable and
  everything else works normally

## Build from source

Requires MinGW-w64 (via [MSYS2](https://www.msys2.org)) with `g++` and `windres`
on `PATH`:

```
pacman -S mingw-w64-x86_64-toolchain
```

Then add `C:\msys64\mingw64\bin` to `PATH` and run:

```bat
build.bat
```

This produces `PerfBooster.exe` in the repository root. A CMake build is also
provided and stays in sync with the same source list:

```bat
cmake -B build -G "MinGW Makefiles"
cmake --build build
```

Dear ImGui is vendored under `vendor/`, so there is nothing else to fetch.

## Layout

```
inc/        headers, mirrored under module folders
src/
  app/        window + tray
  render/     D3D11 device and swap chain
  monitor/    telemetry (PDH, NVML, WMI)
  detect/     game detection
  processes/  services/  tasks/    enumeration + safety classification
  boost/      the reversible engine and its journal
  tweaks/     persistent system tweaks
  profiles/   saved configurations
  ui/         one file per tab, shared helpers in ui_common
  util/       action log, appdata paths, string helpers
tools/      standalone read-only test harnesses
vendor/     Dear ImGui (win32 + dx11 backends)
```

The `tools/` programs are small single-file harnesses used to exercise a module
without launching the UI. They are not part of the app build; compile one
directly, for example:

```bat
g++ -std=c++17 -I inc tools\tasktest.cpp src\tasks\task_manager.cpp src\util\action_log.cpp -o build\tasktest.exe -lole32 -loleaut32
```

## Releasing

Pushing a `v*` tag builds the executable on a Windows runner and attaches it to
a GitHub Release automatically — see
[`.github/workflows/release.yml`](.github/workflows/release.yml).

```bash
git tag -a v0.1.0 -m "v0.1.0"
git push origin v0.1.0
```

## License

MIT — see [LICENSE](LICENSE). Bundled third-party code is listed in
[THIRD-PARTY.md](THIRD-PARTY.md).

## Disclaimer

This app suspends processes, stops services and edits system settings on the
machine it runs on. It is built to be conservative and fully reversible, but it
is provided without warranty of any kind. Use at your own risk.
