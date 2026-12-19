# OP Auto Clicker (Linux — Wayland / Hyprland & X11)

A native **C++20 + Qt6** autoclicker modeled after **OP Auto Clicker** on Windows, built for low-latency clicking on Linux across **Wayland (Hyprland)** and **X11**.

## Why I Made This

I didn't want to use XClicker because I don't trust them, so I built my own from scratch — fully open, readable, and easy to compile yourself.

## Features

- **Classic OP Auto Clicker GUI**:
  - **Click interval**: Hours, minutes, seconds, milliseconds + optional **Random offset (± ms)** and live CPS display.
  - **Click options**: Mouse button (`Left`, `Right`, `Middle`) and Click type (`Single`, `Double`).
  - **Click repeat**: Repeat `N` times or repeat until stopped.
  - **Cursor position**: Current location or **Pick location** (`slurp` crosshair on Wayland, translucent crosshair overlay on X11) with exact `X`/`Y` coordinates.
  - **Action buttons**: `Start (F6)`, `Stop (F6)`, `Hotkey setting` (Toggle or Hold mode), and `Help / Setup >>` (Diagnostics, Always-on-Top, Backend selector, and a built-in **Click Test Pad**).
- **High-Precision C++20 Engine**: Dedicated worker thread with `steady_clock` scheduling and instant cancellation even during multi-second intervals.
- **Multi-Backend Linux Input**:
  1. **Direct `/dev/uinput`** (kernel-level virtual mouse — works on Wayland, Hyprland, and X11 with sub-millisecond latency; uses Hyprland IPC for exact fixed-position moves).
  2. **`ydotool`** (automatic fallback if `ydotoold` is running).
  3. **X11 `XTest`** (native X11 backend).
- **Global Hotkeys**:
  - Monitors `/dev/input/event*` (`evdev`) for global hotkeys on both Wayland and X11, with X11 `XGrabKey` fallback and CLI IPC flags (`--toggle`, `--start`, `--stop`) for compositor keybinds.

## Download (AppImage — Universal Linux)

Download `OP-Auto-Clicker-x86_64.AppImage` from the [Releases](https://github.com/HaveMine/opautoclicker_but_on_linux/releases) page, then run:

```bash
chmod +x OP-Auto-Clicker-x86_64.AppImage
./OP-Auto-Clicker-x86_64.AppImage
```

Works out of the box on Ubuntu 22.04+, Debian 12+, Fedora, Arch Linux, Mint, and other x86_64 distros (Qt6 + Wayland/X11 bundled).

## Dependencies (Build from Source)

- C++20 compiler (`g++` or `clang++`)
- `cmake`, `ninja` (or `make`)
- `qt6-base` (`Qt6::Core`, `Qt6::Gui`, `Qt6::Widgets`, `Qt6::Network`)
- Optional: `slurp` (for Wayland `Pick location`), `ydotool` (fallback backend), `libx11` & `libxtst` (X11 support)

## Build & Run

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/op-autoclicker
```

Run tests:
```bash
ctest --test-dir build --output-on-failure
```

## One-Time Linux / Wayland Setup (Permissions)

To allow direct `/dev/uinput` clicking and global `F6` hotkeys without `sudo`:

```bash
sudo usermod -aG input $USER
echo 'KERNEL=="uinput", GROUP="input", MODE="0660"' | sudo tee /etc/udev/rules.d/99-uinput.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Log out and log back in once for the `input` group membership to take effect.

### Optional Hyprland Keybind
You can also trigger start/stop directly from `~/.config/hypr/hyprland.conf`:

```ini
bind = , F6, exec, /path/to/op-autoclicker --toggle
```
