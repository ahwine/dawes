#!/bin/bash
ACTION=$1
case $ACTION in
up)
    wpctl set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ 5%+
    ;;
down)
    wpctl set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ 5%-
    ;;
mute)
    exec 9>"${XDG_RUNTIME_DIR}/hypr-osd-speaker.lock"
    flock -x 9 || exit 1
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
