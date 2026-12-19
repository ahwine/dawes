# Optional: Twin USB Gamepad Bridge

Maps generic Twin USB (`0810:*`) dual-shock controllers to virtual Xbox 360 (`uinput`) gamepads and hides raw HID nodes from SDL/Proton to avoid duplicate inputs.

## Installation

```bash
install -d "$HOME/.local/bin" "$HOME/.config/systemd/user" "$HOME/.config/environment.d"
install -m 755 gamepad-bridge setup-controllers "$HOME/.local/bin/"
install -m 644 gamepad-bridge.service "$HOME/.config/systemd/user/"
install -m 644 90-controllers.conf "$HOME/.config/environment.d/"
systemctl --user daemon-reload
systemctl --user enable --now gamepad-bridge.service
```
