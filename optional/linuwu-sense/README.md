# Optional: Linuwu-Sense + DAMX (Acer Nitro / Predator Laptops)

This optional module is **only** for Acer Nitro / Predator laptops that use the community `Linuwu-Sense` kernel driver and **DAMX (Div Acer Manager Max)** for fan control, battery charge limits (80%), and NitroSense key detection.

> Skip this directory entirely if you are not using a supported Acer laptop.

## Included Files

- `systemd/linuwu_sense.service` — cleanly unloads `linuwu_sense` during shutdown.
- `systemd/linuwu-sense-ensure.service` — loads or auto-rebuilds `linuwu_sense` before DAMX starts.
- `systemd/damx-daemon.service` — runs `/opt/damx/daemon/DAMX-Daemon`.
- `systemd/nitro-key-detection.service` — listens for the NitroSense hardware key and toggles DAMX.
- `auto-build.sh` — automatically builds and installs `linuwu_sense.ko` across installed kernels (supports both GCC and LLVM/Clang kernels such as CachyOS).
- `nitro-key-detection.sh` — Wayland/Hyprland-aware launcher script for the NitroSense key.
- `damx-toggle` — user-space toggle wrapper installed into `~/.local/bin/damx-toggle`.

## Installation

1. Install upstream [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) into `/opt/Linuwu-Sense` and [DAMX](https://github.com/PXDiv/Div-Acer-Manager-Max) into `/opt/damx`.
2. Ensure `evtest` and your kernel headers (e.g. `linux-headers` or `linux-cachyos-headers`) are installed.
3. Run the helper script:

```bash
chmod +x install-linuwu-sense.sh
./install-linuwu-sense.sh
```
