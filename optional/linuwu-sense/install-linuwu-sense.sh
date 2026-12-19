#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TARGET_USER="${SUDO_USER:-$USER}"

echo "[linuwu-sense] Installing user toggle helper..."
install -d "$HOME/.local/bin"
install -m 755 "$SCRIPT_DIR/damx-toggle" "$HOME/.local/bin/damx-toggle"

echo "[linuwu-sense] Installing system services and scripts (sudo required)..."
sudo install -m 755 "$SCRIPT_DIR/nitro-key-detection.sh" /usr/local/bin/nitro-key-detection.sh
if [ -d /opt/Linuwu-Sense ]; then
    sudo install -m 755 "$SCRIPT_DIR/auto-build.sh" /opt/Linuwu-Sense/auto-build.sh
else
    echo "Warning: /opt/Linuwu-Sense not found. Clone Linuwu-Sense there before enabling linuwu-sense-ensure.service."
fi

for unit in linuwu_sense.service linuwu-sense-ensure.service damx-daemon.service; do
    sudo install -m 644 "$SCRIPT_DIR/systemd/$unit" "/etc/systemd/system/$unit"
done

sed "s|__USER__|${TARGET_USER}|g" "$SCRIPT_DIR/systemd/nitro-key-detection.service"     | sudo tee /etc/systemd/system/nitro-key-detection.service >/dev/null
sudo chmod 644 /etc/systemd/system/nitro-key-detection.service

sudo systemctl daemon-reload
sudo systemctl enable --now linuwu_sense.service linuwu-sense-ensure.service damx-daemon.service nitro-key-detection.service
echo "[linuwu-sense] Done."
