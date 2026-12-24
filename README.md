# HyprLua Brutalist Dotfiles

A modular, universal **Hyprland (HyprLua)** desktop environment and terminal suite built around a high-contrast monochrome brutalist aesthetic, GTK4 layer-shell overlays, dynamic accent theming via Matugen, and native C helper utilities.

Designed to work cleanly on any Linux machine (Intel, AMD, NVIDIA, desktop, or laptop), with hardware-specific modules such as **Linuwu-Sense / DAMX** (Acer Nitro/Predator) and **standalone power tuning (`hypr-powerd`)** cleanly isolated under `optional/`.

---

## Preview

### Desktop, System Tray & Recording Indicator
![Desktop Overview](assets/screenshots/desktop.png)

### Brutalist Notification Popups (`notif-popup-daemon`: Hover `X`, `Show in Files`, Mention Variant)
![Notification Popups](assets/screenshots/notification-popups.png)

### Control Center (`SUPER + A`) & Media Player (`SUPER + SHIFT + M`)
| Control Center | Media Player |
| --- | --- |
| ![Control Center](assets/screenshots/control-center.png) | ![Media Player](assets/screenshots/media-player.png) |

### Zunder Launcher (`SUPER`) & Power Menu (`SUPER + X`)
| Zunder Launcher (Thin Blinking Caret) | Power Menu |
| --- | --- |
| ![Zunder Launcher](assets/screenshots/zunder-launcher.png) | ![Power Menu](assets/screenshots/power-menu.png) |

---

## Features

### Hyprland & Window Management (`config/hypr/`)
- **Modular HyprLua architecture**: split cleanly across `monitors.lua`, `env.lua`, `core.lua`, `binds.lua`, `rules.lua`, `autostart.lua`, and `theme_colors.lua`, plus automatic loading of an optional per-machine `~/.config/hypr/modules/local.lua`.
- **Universal defaults**: monitor auto-detection (`preferred, auto, auto`) and GPU-agnostic Wayland environment variables.
- **Custom Nightlight shader**: real-time GLSL screen shader (`shaders/nightlight.frag`) controlled from the Control Center.
- **Session security & power**: Hyprlock, Hypridle, idle-guard, and keyboard-layout-safe lock scripts.

### Custom GTK4 Desktop Shell (`scripts/` + `src/modals/`)
- **Single-active modal manager (`hypr-modal-mgr`)**: ensures at most one overlay is visible at any time (`SUPER + N` followed by `SUPER + A` closes the previous panel automatically). Instant C Unix-socket IPC triggers eliminate Python startup lag.
- **Control Center (`SUPER + A`)**: Wi-Fi, Bluetooth, Airplane Mode, Night Light color temperature, Caffeine, Location, Power Mode, block-style Brightness & Volume sliders, and live CPU/RAM meters.
- **Brutalist Notification Server & Popups (`notif-popup-daemon`)**: full native `org.freedesktop.Notifications` DBus server (with `org.dunstproject.cmd0` compatibility for `dunstctl`) rendering `400px` cards with `12px` vertical gaps, inverted Mention cards, and `Show in Files` buttons for saved screenshots and recordings. Features smooth slide/fade enter & exit animations, pointer hover highlight with an animated header `X` close button, strict hover-pause, and live `ActionInvoked` dispatch so clicking a popup or history card jumps straight into the exact app workspace, window, and content (Discord channel/DM, Telegram chat, browser tab).
- **Notification Center (`SUPER + N`) & Agent Turn Notifier**: unified notification history panel aligned cleanly with the Control Center (`404x524`, stable sizing with DND active), supporting both keyboard and pointer navigation (`Open` / `Delete` / `DND` / `Clear All`), persistent open state until explicitly dismissed or superseded, plus `agent-turn-notify` for cross-workspace Codex / Antigravity / OpenCode alerts with matching ASCII brand marks, automatic short task titles, and response summaries.
- **Collapsible System Tray & Animated Notification Bell (`SUPER + B`)**: GTK4 Layer-Shell `StatusNotifierWatcher` tray drawer positioned flush left of CPU with per-app status badges (red dot for Discord/Telegram unread notifications, blinking red dot for OBS/Kooha recording, white dot for Spotify/VLC playback), right-click `Open | Exit` action strip, and a synchronized top-bar notification bell whose unread counter retracts smoothly into the bell on clear.
- **Clock & Weather Popover**: interactive monthly calendar and Open-Meteo weather popover triggered from Waybar.
- **Media Player Panel & Universal Screen Recording Notifications**: MPRIS controller with album art, progress bar, playback controls, a live blinking `REC MM:SS` top-bar indicator, and universal screen-recording detection (OBS Studio, Kooha, `wf-recorder`, `wl-screenrec`, `gpu-screen-recorder`, `ffmpeg`, and any app writing a video recording) that emits `Recording Started` and `Recording Saved` (with `Show in Files`) notifications automatically.
- **System & Display OSDs**: live on-screen indicators for Volume, Microphone Mute, Brightness, Caps Lock, Num Lock, Touchpad, and Multi-Monitor display switching (`SUPER + P`).
- **Power Menu, Emoji Picker & Polkit Agent**: unified brutalist GTK4 dialogs matching the desktop theme.
- **Capture & Device Utilities**: `snipping-tool`, `grim-screenshot`, `screen-recorder`, `battery-monitor`, `device-monitor`, `bt-agent-daemon`, and `wifi-portal-login`.

### Status Bar, Launcher & File Manager Enhancements
- **Waybar (`config/waybar/`)**: sharp monochrome top bar with custom Python modules for Media, Wi-Fi, Bluetooth, Airplane Mode, Caffeine, Notification Bell spacer, and Battery (power icon intentionally omitted in favor of `SUPER + X`).
- **Zunder Launcher (`config/zunder/` + `src/zunder-block-cursor/`)**: monochrome launcher theme paired with a custom `LD_PRELOAD` GTK4/Pango hook that renders a thin translucent vertical caret with idle blinking. Includes an optional clipboard-search optimization patch (`optional/zunder-patches/`).
- **Thunar Enhanced (`config/Thunar/` + `src/thunar-diskbar/`)**: custom GTK3 `LD_PRELOAD` hook adding a disk-usage status bar, direct clipboard image pasting, and sequential dialog ordering so file-conflict prompts (`Confirm to replace files`) appear cleanly before the progress window.

### Full Terminal, Editor & CLI Suite
- **Terminal & Shell**: `kitty` (Firefox default URL opener + monochrome theme), `zsh` (modular `~/.config/zsh/` + Powerlevel10k / Starship fallback), `tmux`, `fzf`, `bat`, `eza`.
- **Monitoring & Media**: `btop`, `cava` (with custom shaders), `fastfetch`, `yazi`, `zathura`, `flameshot`.
- **Editor**: `nvim` (`lazy.nvim` setup, `init.lua`, `lua/`, `after/`, `plugin/`).
- **Unified Theming**: `matugen` templates, `gtk-3.0`, `gtk-4.0`, `qt-brutalist`, `waypaper`, `zunder-monochrome` icon theme, and `apply-sddm-theme`.

---

## Repository Structure

```text
dotfiles/
├── install.sh                    # Universal interactive installer with automatic backup
├── packages/
│   ├── arch-official.txt         # Official Arch / CachyOS pacman packages
│   └── arch-aur.txt              # AUR / third-party packages
├── assets/
│   ├── icons/zunder-monochrome/  # Bundled monochrome icon theme
│   ├── screenshots/              # Preview screenshots
│   └── wallpapers/default.jpeg   # Default desktop & lockscreen wallpaper
├── config/                       # Deployed to ~/.config/
├── home/                         # Deployed to ~/ (.zshrc, .p10k.zsh, .Xresources)
├── scripts/                      # Deployed to ~/.local/bin/
├── src/
│   ├── modals/                   # Instant C IPC trigger binaries + Makefile
│   ├── thunar-diskbar/           # Thunar GTK3 LD_PRELOAD enhancement + Makefile
│   └── zunder-block-cursor/      # Zunder GTK4/Pango caret LD_PRELOAD hook + Makefile
└── optional/
    ├── linuwu-sense/             # Acer Nitro / Predator Linuwu-Sense + DAMX (opt-in)
    ├── hypr-powerd/              # Standalone Intel + NVIDIA Optimus power/UV daemon (opt-in)
    ├── gpu-profiles/             # Per-GPU HyprLua env snippets for modules/local.lua
    ├── gamepad-bridge/           # Twin USB -> virtual Xbox 360 gamepad bridge (opt-in)
    ├── zunder-patches/           # Zunder v0.6.0 clipboard search optimization patch
    └── flameshot-patches/        # Flameshot v15.0.0 copy-after-save patch + build script
```

---

## Step-by-Step Installation (Arch / CachyOS)

### 1. Install Required Packages

```bash
# Official packages
sudo pacman -S --needed $(grep -vE '^\s*(#|$)' packages/arch-official.txt)

# AUR packages (using paru or yay)
paru -S --needed $(grep -vE '^\s*(#|$)' packages/arch-aur.txt)
```

> If you are on another Linux distribution, install the equivalent Wayland, GTK4 (`gtk4-layer-shell`), Hyprland/HyprLua, Python GObject, and `gcc`/`make` packages from your package manager before running `install.sh`.

### 2. Clone & Run the Installer

```bash
git clone https://github.com/ahwine/dotfiles.git ~/dotfiles
cd ~/dotfiles
chmod +x install.sh
./install.sh
```

What `install.sh` does automatically:
1. Backs up any existing configs in `~/.config/` and `~/` to `~/.dotfiles-backup-YYYYMMDD-HHMMSS/`.
2. Copies all universal configs, scripts, wallpaper, and the `zunder-monochrome` icon theme.
3. Expands `__HOME__` path templates to your actual `$HOME` and compiles the cursor `dconf` profile.
4. Compiles and installs all native C modal triggers (`src/modals/`), `libthunar-diskbar.so`, and `libzunder-block-cursor.so`.
5. Prompts (optionally) for a GPU profile (`~/.config/hypr/modules/local.lua`) and optional hardware modules.
6. Reloads and enables the systemd user services for the desktop shell daemons.

### 3. Log Into Hyprland

Log out of your current session and sign in to **Hyprland** (or run `hyprctl reload` if already inside Hyprland).

---

## Keybindings

| Shortcut | Action |
| --- | --- |
| `SUPER` (tap) | Toggle Zunder launcher / close active modal |
| `SUPER + Q` | Open Kitty terminal |
| `SUPER + E` | Open Thunar file manager |
| `SUPER + Z` | Open Firefox |
| `SUPER + A` | Toggle Control Center |
| `SUPER + N` | Toggle Notification Center |
| `SUPER + B` | Toggle System Tray |
| `SUPER + X` | Toggle Power Menu |
| `SUPER + V` | Open Clipboard History (Zunder) |
| `SUPER + .` | Toggle Emoji Picker |
| `SUPER + W` | Toggle Waypaper wallpaper picker |
| `SUPER + SHIFT + M` | Toggle Media Player panel |
| `SUPER + P` | Display Switcher OSD |
| `SUPER + SHIFT + S` / `Print` | Snipping Tool |
| `SUPER + SHIFT + R` | Open OBS Studio |
| `SUPER + L` | Lock screen (Hyprlock) |
| `SUPER + C` | Close active window |
| `SUPER + Space` | Toggle floating window |
| `SUPER + F` | Toggle fullscreen |
| `SUPER + ALT + P` | Toggle pseudo-tiling |
| `SUPER + 1..5` | Switch workspace |
| `SUPER + SHIFT + 1..5` | Move window to workspace and follow |
| `SUPER + R` | Enter window resize submap (`H/J/K/L` or arrows) |

---

## Optional Modules

Every hardware-specific component is kept completely out of the default universal setup:

- **[Linuwu-Sense + DAMX](optional/linuwu-sense/README.md)**: Systemd services, auto-rebuild script for GCC/Clang kernels, and NitroSense key detection for **Acer Nitro / Predator** laptops.
- **[Standalone Power Daemon (`hypr-powerd`)](optional/hypr-powerd/README.md)**: Optional root daemon providing `auto`, `powersave`, `balanced`, and `performance` CPU/iGPU profiles plus NVIDIA RTX clock-capping and V/F curve undervolting (`cap1800`, `uv75`, `uv100`, `uv125`). Without this module, the Control Center gracefully runs in standard mode and you can use `power-profiles-daemon` instead.
- **[GPU Profiles](optional/gpu-profiles/README.md)**: Ready-made `local.lua` templates for Intel+NVIDIA hybrid, NVIDIA-only, AMD, and Intel GPUs.
- **[Gamepad Bridge](optional/gamepad-bridge/README.md)**: Virtual Xbox 360 bridge for generic Twin USB (`0810:*`) controllers.
- **[Zunder v0.6.0 Patch](optional/zunder-patches/README.md)**: Clipboard search caching, pinned clipboard history, tiered app search ranking, and update-check removal patch for Zunder `v0.6.0`.
- **[Flameshot v15.0.0 Patch](optional/flameshot-patches/README.md)**: `copyAfterSave` patch so Ctrl+S saves the screenshot and also copies it to the clipboard (silently via `wl-copy`, no extra copy notification), while Ctrl+C stays copy-only.
- **[OpenCode Notification Plugin](optional/opencode-notify/README.md)**: Local OpenCode (`v2.6+`) plugin forwarding turn completions to `agent-turn-notify` with the OpenCode ASCII logo, concise title, reply preview, and click-to-focus support.

---

## License

Released under the [MIT License](LICENSE).
