#!/bin/bash
ACTION=$1 # up | down

exec 9>"${XDG_RUNTIME_DIR:-/tmp}/hypr-osd-brightness.lock"
flock -w 0.5 9 || exit 0

case $ACTION in
up)
    brightnessctl -q -d intel_backlight -n set 5%+
    ;;
down)
    brightnessctl -q -d intel_backlight -n set 5%-
    ;;
esac

BRIGHTNESS=$(brightnessctl -d intel_backlight get)
MAX=$(brightnessctl -d intel_backlight max)
PERCENT=$(((BRIGHTNESS * 100 + MAX / 2) / MAX))

"$HOME/.local/bin/hypr-osd" "brightness $PERCENT"
