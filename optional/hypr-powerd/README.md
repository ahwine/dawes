# Optional: Standalone Power Daemon (`hypr-powerd`)

This optional root daemon provides four power modes (`auto`, `powersave`, `balanced`, `performance`), Intel RAPL power limits, Intel iGPU frequency profiles, and passive Optimus D3 detection with NVIDIA RTX clock-capping and V/F curve undervolting (`cap1800`, `uv75`, `uv100`, `uv125`), including automatic Xid and boot-crash safeguards.

> **Hardware Note:** Default stock ceilings inside `hypr-powerd` (`STOCK_PL1_W`, `STOCK_PL2_W`, `STOCK_RTX_MAX_MHZ`) are tuned for an Intel 13th-Gen H-series + NVIDIA RTX 2050 laptop. Review and adjust lines 30–50 of `hypr-powerd` to match your own hardware before enabling, or skip this module and use `power-profiles-daemon` instead.

## Installation

```bash
install -d "$HOME/.local/bin"
install -m 755 hypr-powerd hypr-powerctl hypr-power-setup "$HOME/.local/bin/"
sudo install -m 755 hypr-powerd /usr/local/bin/hypr-powerd
sudo install -m 644 hypr-powerd.service /etc/systemd/system/hypr-powerd.service
sudo systemctl daemon-reload
sudo systemctl enable --now hypr-powerd.service
```

Once enabled, the Power & GPU preset controls in the Hyprland Control Center (`SUPER + A`) activate automatically.
