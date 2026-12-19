#!/bin/bash
# Toggle default microphone mute and notify hypr-osd
exec 9>"${XDG_RUNTIME_DIR}/hypr-osd-mic.lock"
flock -x 9 || exit 1
wpctl set-mute @DEFAULT_AUDIO_SOURCE@ toggle || exit 1
STATUS=$(wpctl get-volume @DEFAULT_AUDIO_SOURCE@) || exit 1
MUTED=0
[[ $STATUS == *"[MUTED]"* ]] && MUTED=1
"$HOME/.local/bin/hypr-osd" "mic-mute $MUTED"
