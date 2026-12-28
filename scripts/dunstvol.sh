#!/bin/bash
ACTION=$1

exec 9>"${XDG_RUNTIME_DIR:-/tmp}/hypr-osd-speaker.lock"
flock -w 0.5 9 || exit 0

case $ACTION in
up)
    wpctl set-mute @DEFAULT_AUDIO_SINK@ 0
    wpctl set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ 5%+
    ;;
down)
    wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-
    ;;
mute)
    wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle || exit 1
    ;;
esac

STATUS=$(wpctl get-volume @DEFAULT_AUDIO_SINK@) || exit 1
VOLUME=$(printf '%s\n' "$STATUS" | awk '{printf "%d", ($2 * 100) + 0.5}')
MUTED=0
[[ $STATUS == *"[MUTED]"* ]] && MUTED=1

if [ "$ACTION" = "mute" ]; then
    "$HOME/.local/bin/hypr-osd" "speaker-mute $MUTED $VOLUME"
else
    "$HOME/.local/bin/hypr-osd" "volume $VOLUME $MUTED"
fi
