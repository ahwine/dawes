#!/bin/bash
ACTION=$1 # up | down

case $ACTION in
up)
    brightnessctl set 5%+ -n
    ;;
down)
    brightnessctl set 5%- -n
    ;;
esac

BRIGHTNESS=$(brightnessctl get)
MAX=$(brightnessctl max)
PERCENT=$(((BRIGHTNESS * 100 + MAX / 2) / MAX))

"$HOME/.local/bin/hypr-osd" "brightness $PERCENT"
