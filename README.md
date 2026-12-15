# ViceFPS

FPS and telemetry overlay for **VODKA**, loaded as a `.asi` plugin by **VISE**.

The HUD is drawn in its **own window** (Direct2D) that is transparent and click-through. It **never touches the game's swapchain**, so it works alongside DLSS-G / Streamline, XeSS-FG and RTXMFG without conflicts.

## Screenshots

| HUD with frame generation (Detailed mode) | In-game menu (F1) |
|---|---|
| ![HUD with frame generation](docs/img/hud-frame-gen.png) | ![ViceFPS menu](docs/img/menu.png) |

## Features

- FPS and frametime, color-coded (green / yellow / red) by configurable thresholds
- Min / avg / max, 1% low and 0.1% low over a configurable time window
- FPS graph
- **Frame generation**: shows base FPS and generated FPS (DLSS-G, XeSS-FG, RTXMFG)
- GPU (NVIDIA, via NVML): usage, temperature, core clock, memory clock, fan, power draw, total VRAM
- Process VRAM and budget (DXGI)
- CPU: name, total usage, per-core usage, clock
- System and process RAM
- Clock and session time
- Mouse-driven in-game menu (**F1**): mode, position, opacity, background, size, language, move with the mouse
- 4 modes: **Compact** (FPS only), **Normal**, **Detailed** (graph), **Full** (all telemetry)
- 7 positions: corners, top/bottom center, or custom
- Languages: Português, English, Español, Italiano, Русский (`auto` follows Windows)
- No VC++ Redistributable required

## Requirements

- Windows 10/11 x64
- VODKA with **VISE** installed
- NVIDIA GPU for full GPU telemetry (on other cards everything else works; GPU stats show as unavailable)

## Installation

1. Download `ViceFPS.zip` from [Releases](../../releases).
2. Copy `ViceFPS.asi` into VISE's `plugins` folder (the folder containing `vise.ini`).
3. Start the game. `ViceFPS.ini` is created next to the `.asi` on first run.
4. Press **F1** to open the menu.

To disable it, rename it to `ViceFPS.asi.disabled` (or use the VODKA Mod Manager).

## Configuration (`ViceFPS.ini`)

The file is UTF-8 and can be edited from the menu, by hand, or with the Mod Manager. Comments are preserved.

### `[ViceFPS]`

| Key | Default | Description |
|---|---|---|
| `Language` | `auto` | `auto`, `pt`, `en`, `es`, `it`, `ru` |
| `Enabled` | `1` | HUD visible when the game starts |
| `Mode` | `1` | `0` Compact, `1` Normal, `2` Detailed, `3` Full |
| `Position` | `0` | `0` top left, `1` top center, `2` top right, `3` bottom left, `4` bottom center, `5` bottom right, `6` custom |
| `CustomX` / `CustomY` | `0.020` | Custom position, as a fraction of the screen (0.0–1.0) |
| `Margin` | `16` | Distance from the screen edge (px at 1080p) |
| `Background` | `1` | Panel with background (`0` = outlined text only) |
| `Opacity` | `0.80` | Overlay opacity (0.10–1.00) |
| `Scale` | `1.00` | HUD scale (0.5–3.0); already adapts to resolution |
| `FpsGood` / `FpsWarn` | `60` / `30` | FPS color thresholds |
| `GraphFrames` | `120` | Samples shown in the graph (30–1000) |
| `StatsWindowSec` | `10` | Window (s) for 1% low, 0.1% low and average (1–60) |
| `UpdateMs` | `500` | FPS sampling interval in ms (50–2000) |
| `ShowClock` | `1` | Clock and session time in Full mode |

### `[Keys]`

Accept a key name (`F1`..`F12`) or a [virtual-key code](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes) (e.g. `0x70`). `0` = no hotkey.

| Key | Default | Action |
|---|---|---|
| `Menu` | `F1` | Open/close the menu |
| `ToggleHud` | `0` | Show/hide the HUD |
| `CycleMode` | `0` | Next mode |
| `CyclePosition` | `0` | Next position |
| `ToggleBackground` | `0` | Background on/off |
| `EditPosition` | `0` | Move with the mouse |
| `ResetStats` | `0` | Reset min/avg/max and the graph |

## How it works

| Data | Source |
|---|---|
| FPS / frametime | VODKA window title (no hook) |
| Generated frames | **Read-only** hook (MinHook) on `slDLSSGGetState` / `xefgSwapChainGetLastPresentStatus`, which VODKA already calls every frame; or `RTXMFG-Universal.status.json` |
| GPU | NVML (`nvml.dll` from the NVIDIA driver) |
| Process VRAM | DXGI `QueryVideoMemoryInfo` |
| CPU / RAM | PDH and PSAPI |

Log file: `ViceFPS.log`, next to the `.asi`.

## Building

Requires Visual Studio 2022 or newer (Desktop development with C++) and CMake ≥ 3.20. Clone with submodules:

```powershell
git clone --recursive https://github.com/Nickollasgarroio/ViceFPS.git
cd ViceFPS
cmake -S . -B build -A x64
cmake --build build --config Release --target ViceFPS
# output: build/Release/ViceFPS.asi
```

Test targets (outside the game): `vicefps_host` (loads the `.asi` into a window), `menu_test` + `fake_sl` (menu and frame generation with a fake Streamline).

CI ([`.github/workflows/build.yml`](.github/workflows/build.yml)) builds on every push and publishes `ViceFPS.zip` as a Release when a `v*` tag is pushed.

## Project layout

```
src/
  main.cpp       .asi entry point, log, init thread
  config.cpp     ViceFPS.ini read/write (UTF-8)
  fpssource.cpp  FPS from the window title + RTXMFG status
  fgcount.cpp    generated-frame counting (DLSS-G / XeSS-FG)
  telemetry.cpp  GPU, CPU, RAM, VRAM
  input.cpp      keyboard and mouse
  overlay.cpp    HUD and menu windows (Direct2D / DirectWrite)
  lang.cpp       translations
test/            test programs
third_party/minhook
```

## License

[MIT](LICENSE). MinHook: BSD 2-Clause.

Independent project; contains no game files and is not affiliated with the game's developer or publisher.
