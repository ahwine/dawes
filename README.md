<p align="center">
  <img src="assets/branding/dawes-banner.gif" width="100%" alt="Dawes ASCII dot snake banner">
</p>

<h1 align="center">Dawes</h1>

<p align="center">
  <strong>My personal monochrome brutalist Hyprland desktop environment.</strong><br>
  Modular HyprLua configuration, custom GTK4 layer-shell daemons, native C helpers, and opt-in hardware modules.
</p>

<p align="center">
  <a href="https://github.com/ahwine/dawes/commits/main"><img src="https://img.shields.io/github/last-commit/ahwine/dawes/main?style=flat-square" alt="Last commit"></a>
  <a href="https://github.com/ahwine/dawes/stargazers"><img src="https://img.shields.io/github/stars/ahwine/dawes?style=flat-square" alt="GitHub stars"></a>
  <a href="./LICENSE"><img src="https://img.shields.io/github/license/ahwine/dawes?style=flat-square" alt="License"></a>
  <img src="https://img.shields.io/badge/Hyprland-HyprLua-00a8e8?style=flat-square" alt="Hyprland HyprLua">
  <img src="https://img.shields.io/badge/Shell-GTK4%20Layer--Shell-4a86cf?style=flat-square" alt="GTK4 Layer-Shell">
</p>

<p align="center">
  <a href="#overview">Overview</a> ·
  <a href="#preview">Preview</a> ·
  <a href="#features">Features</a> ·
  <a href="#stack">Stack</a> ·
  <a href="#installation">Installation</a> ·
  <a href="#keybindings">Keybindings</a> ·
  <a href="#optional-modules">Optional</a> ·
  <a href="#project-structure">Structure</a>
</p>

---

## Overview

**Dawes** is my personal Hyprland dotfiles repository, built around a flat monochrome interface: zero border radius, `1px` structural borders, high-contrast black and off-white surfaces, and JetBrainsMono typography.

Although tailored to my daily workflow on Arch/CachyOS, everything deployed by default is kept hardware-agnostic so it runs cleanly on Intel, AMD, or NVIDIA machines. Laptop-specific and vendor-specific extras (Acer Linuwu-Sense / DAMX, `hypr-powerd`, per-GPU HyprLua overrides, Twin USB gamepad bridge, and upstream patches) live under `optional/` so they stay out of the way unless explicitly enabled.

## Preview

<p align="center">
  <img src="assets/screenshots/desktop.png" width="100%" alt="Dawes HyprLua desktop with Waybar, live media controls, and collapsible system tray">
</p>

<p align="center">
  <img src="assets/screenshots/control-center-subpages.png" width="100%" alt="Unified Control Center subpages: Wi-Fi, Bluetooth, Night Light, and Power Mode">
</p>

<p align="center">
  <img src="assets/screenshots/control-center.png" width="49%" alt="Control Center main view">
  <img src="assets/screenshots/screen-recorder.png" width="49%" alt="Right-side GTK4 Screen Recorder panel powered by gpu-screen-recorder">
</p>

<p align="center">
  <img src="assets/screenshots/notification-popups.png" width="49%" alt="Brutalist monochrome notification popups with Show in Files actions">
  <img src="assets/screenshots/screenshot-overlay.png" width="49%" alt="Multi-mode Wayland screenshot overlay with floating SVG mode switcher">
</p>

<p align="center">
  <img src="assets/screenshots/zunder-launcher.png" width="32%" alt="Zunder application launcher">
  <img src="assets/screenshots/media-player.png" width="32%" alt="MPRIS media player panel with album art">
  <img src="assets/screenshots/power-menu.png" width="32%" alt="Brutalist GTK4 power menu">
</p>

## Features

- Modular HyprLua configuration split across `monitors.lua`, `env.lua`, `core.lua`, `binds.lua`, `rules.lua`, `autostart.lua`, and `theme_colors.lua`, with automatic loading of `~/.config/hypr/modules/local.lua` for machine-specific tweaks.
- Unified GTK4 Control Center (`SUPER + A`) with hidden scrollbars, inline Wi-Fi password and hidden-network drawers, an Advanced Wi-Fi page (DHCP/manual IPv4, Cloudflare/Google/Quad9/AdGuard DNS presets, metered flag, MAC randomization), Bluetooth and live gamepad tester, Hardware CRTC Gamma Night Light (warm eyes while recordings and screenshots stay neutral), Caffeine timer, Location toggle, Power Mode telemetry, Sound mixer, and Display controls.
- Native `org.freedesktop.Notifications` DBus server (`notif-popup-daemon`) and history panel (`SUPER + N`) with `12px` card spacing, consistent dark monochrome cards, hover-pause with header close button, `Show in Files` actions with missing-file feedback for saved captures, click-to-content `ActionInvoked` dispatch, and `agent-turn-notify` support for Codex, Antigravity, and OpenCode.
- Right-side GTK4 Layer-Shell Screen Recorder panel (`SUPER + R`) powered by `gpu-screen-recorder` (zero-copy KMS / VA-API up to 120 FPS, HEVC/H.264, CFR/VFR, Display/Window/Region capture, desktop and mic audio selection), paired with a minimal blinking red dot top-bar indicator and `Recording Saved` notifications.
- Multi-mode Wayland screenshot workflow (`SUPER + SHIFT + S` / `Print`) entering Flameshot Rectangle immediately with a floating top-center SVG icon switcher for Rectangle, Window (dimming only unselected areas), Fullscreen (clean capture without overlay or bar), and Freeform lasso capture, with Flameshot running silently from boot and hidden from the system tray.
- Collapsible GTK4 Layer-Shell system tray (`SUPER + B`) positioned next to the CPU meter, per-app activity dots, right-click `Open | Exit` strip, and a synchronized notification bell indicator.
- Instant C Unix-socket triggers (`src/modals/`) and `hypr-gamma-daemon` keeping panel toggles and hardware CRTC Night Light responsive without Python cold-start latency, coordinated by `hypr-modal-mgr` so only one overlay stays open at a time.
- Custom `LD_PRELOAD` enhancements for Thunar (`src/thunar-diskbar/`, adding a disk-usage bar and direct clipboard image paste) and Zunder (`src/zunder-block-cursor/`, rendering a thin blinking vertical caret).
- Complete CLI and terminal suite including Kitty, modular Zsh, Neovim (`lazy.nvim`), Tmux, Yazi, Btop, Cava with custom shaders, Fastfetch, Bat, Fzf, and Zathura.

## Stack

| Layer | Component | Notes |
| :--- | :--- | :--- |
| Compositor | Hyprland (HyprLua) | Modular Lua configs + custom `nightlight.frag` shader |
| Status bar | Waybar | Monochrome top bar + custom status scripts |
| App launcher | Zunder | Monochrome theme, clipboard history, custom caret hook |
| Desktop overlays | Python + GTK4 + Libadwaita | Control Center, Notification Center/Popups, Tray, Media, Clock, OSDs, Power Menu |
| Instant triggers | C (`src/modals/`) | Native Unix-socket IPC wrappers for zero-lag keybind toggles |
| Terminal & shell | Kitty + Zsh | Firefox URL opener, Powerlevel10k / Starship, modular `~/.config/zsh/` |
| Editor & files | Neovim + Yazi + Thunar | `lazy.nvim` config, Thunar diskbar & clipboard paste hook |
| Theme sync | Matugen + GTK3/4 + Qt QSS | Dynamic color templates + bundled `zunder-monochrome` icon theme |

## Installation

Targeted at Arch Linux and Arch-based distributions (such as CachyOS). On other distributions, install the matching Wayland, Hyprland, GTK4 (`gtk4-layer-shell`), Python GObject, and `gcc`/`make` packages first.

### 1. Install packages

```bash
# Official Arch repositories
sudo pacman -S --needed $(grep -vE '^\s*(#|$)' packages/arch-official.txt)

# AUR packages (paru or yay)
paru -S --needed $(grep -vE '^\s*(#|$)' packages/arch-aur.txt)
```

### 2. Clone and run the installer

```bash
git clone https://github.com/ahwine/dawes.git ~/dawes
cd ~/dawes
chmod +x install.sh
./install.sh
```

Running `install.sh` performs these steps automatically:

1. Moves existing files in `~/.config/` and `~/` into `~/.dotfiles-backup-YYYYMMDD-HHMMSS/`.
2. Copies all universal configs, scripts, default wallpaper, and the `zunder-monochrome` icon theme.
3. Replaces `__HOME__` template paths with your actual `$HOME` and compiles the cursor `dconf` database.
4. Builds and installs the C IPC triggers (`src/modals/`), `libthunar-diskbar.so`, and `libzunder-block-cursor.so`.
5. Prompts optionally for a GPU profile (`~/.config/hypr/modules/local.lua`) and hardware-specific modules.
6. Reloads systemd user units and enables the desktop shell daemons.

Set `NON_INTERACTIVE=1 ./install.sh` to skip interactive prompts and deploy universal defaults only.

### 3. Start Hyprland

Log out and select Hyprland at your display manager, or run `hyprctl reload` if you are already inside a Hyprland session.

## Keybindings

| Shortcut | Action |
| :--- | :--- |
| `SUPER` (tap) | Toggle Zunder launcher or close the active overlay |
| `SUPER + Q` | Open Kitty terminal |
| `SUPER + E` | Open Thunar file manager |
| `SUPER + Z` | Open Firefox |
| `SUPER + A` | Toggle Control Center |
| `SUPER + N` | Toggle Notification Center |
| `SUPER + B` | Toggle System Tray drawer |
| `SUPER + X` | Toggle Power Menu |
| `SUPER + V` | Open Clipboard History |
| `SUPER + .` | Toggle Emoji Picker |
| `SUPER + W` | Toggle Waypaper wallpaper picker |
| `SUPER + SHIFT + M` | Toggle Media Player panel |
| `SUPER + P` | Open Display Switcher OSD |
| `SUPER + R` / `SUPER + SHIFT + R` | Toggle Screen Recorder panel (`gpu-screen-recorder`) |
| `SUPER + ALT + R` | Enter Window Resize mode |
| `SUPER + SHIFT + S` / `Print` | Launch Multi-Mode Screenshot (Rectangle, Window, Fullscreen, Freeform) |
| `SUPER + L` | Lock screen with Hyprlock |
| `SUPER + C` | Close active window |
| `SUPER + Space` | Toggle floating mode |
| `SUPER + F` | Toggle fullscreen |
| `SUPER + ALT + P` | Toggle pseudo-tiling |
| `SUPER + 1..5` | Switch workspace |
| `SUPER + SHIFT + 1..5` | Move active window to workspace |

## Optional modules

All machine-specific configs and upstream source patches stay isolated under `optional/`:

| Module | Purpose |
| :--- | :--- |
| [Linuwu-Sense + DAMX](optional/linuwu-sense/README.md) | Kernel module auto-rebuild, systemd units, and NitroSense key handling for Acer Nitro/Predator laptops |
| [hypr-powerd](optional/hypr-powerd/README.md) | Root power daemon for `auto`/`powersave`/`balanced`/`performance` profiles and NVIDIA RTX clock-cap/V-F presets |
| [GPU Profiles](optional/gpu-profiles/README.md) | Ready-to-copy `local.lua` templates for Intel+NVIDIA hybrid, NVIDIA-only, AMD, and Intel systems |
| [Gamepad Bridge](optional/gamepad-bridge/README.md) | Virtual Xbox 360 bridge for generic Twin USB (`0810:*`) controllers |
| [Zunder v0.6.0 Patch](optional/zunder-patches/README.md) | Pinned clipboard history, clipboard search caching, tiered app ranking, and update-check removal |
| [Flameshot v15.0.0 Patch](optional/flameshot-patches/README.md) | Adds `copyAfterSave` so `Ctrl+S` saves and silently copies to clipboard via `wl-copy` |
| [OpenCode Notify](optional/opencode-notify/README.md) | Local OpenCode plugin forwarding turn completions to `agent-turn-notify` with click-to-focus |

## Project structure

```text
dotfiles/
├── install.sh                    # Interactive universal installer with automatic backups
├── packages/
│   ├── arch-official.txt         # Official Arch / CachyOS pacman package list
│   └── arch-aur.txt              # AUR package list
├── assets/
│   ├── branding/                 # Dawes ASCII-dot snake banner GIF & SVG
│   ├── icons/zunder-monochrome/  # Bundled monochrome icon theme
│   ├── screenshots/              # Desktop and panel preview images
│   └── wallpapers/               # Default desktop and lockscreen wallpaper
├── config/                       # User configs deployed to ~/.config/
├── home/                         # Home dotfiles (.zshrc, .p10k.zsh, .Xresources)
├── scripts/                      # GTK4 shell daemons and utilities deployed to ~/.local/bin/
├── src/
│   ├── modals/                   # Native C Unix-socket IPC triggers
│   ├── thunar-diskbar/           # Thunar GTK3 LD_PRELOAD enhancement
│   └── zunder-block-cursor/      # Zunder GTK4/Pango caret LD_PRELOAD hook
└── optional/                     # Opt-in hardware modules and upstream patches
```

## License

This repository is licensed under the [MIT License](./LICENSE).
