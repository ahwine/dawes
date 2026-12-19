#!/usr/bin/env python3
import json
import os
import time

CAFFEINE_STATE_FILE = "/tmp/hypr-caffeine.state"
CC_STATE_FILE = os.path.expanduser("~/.config/hypr/control-center-state.json")


def get_caffeine_status() -> tuple[bool, float]:
    now = time.time()
    if os.path.exists(CAFFEINE_STATE_FILE):
        try:
            with open(CAFFEINE_STATE_FILE, "r") as f:
                exp = float(f.read().strip() or "0")
            if exp == 0:
                return True, 0.0
            if exp > now:
                return True, exp - now
            return False, 0.0
        except Exception:
            pass

    if os.path.exists(CC_STATE_FILE):
        try:
            with open(CC_STATE_FILE, "r") as f:
                data = json.load(f)
            caff = data.get("caffeine", {})
            if bool(caff.get("enabled", False)):
                exp = float(caff.get("expire_time", 0) or 0)
                if exp == 0:
                    return True, 0.0
                if exp > now:
                    return True, exp - now
        except Exception:
            pass

    return False, 0.0


def main():
    active, rem_s = get_caffeine_status()
    if active:
        if rem_s > 0:
            mins = max(1, int(round(rem_s / 60.0)))
            detail = f"Screen stays awake ({mins}m remaining)"
        else:
            detail = "Screen stays awake (No timer)"
        payload = {
            "text": "󰅶",
            "tooltip": f"<b>󰅶 Caffeine Mode: ON</b>\n{detail}\nClick to turn off • Right-click for presets",
            "class": "caffeine-active",
        }
    else:
        payload = {
            "text": "󰛊",
            "tooltip": "<b>󰛊 Caffeine Mode: OFF</b>\nNormal screen idle and sleep active\nClick to turn on • Right-click for presets",
            "class": "caffeine-inactive",
        }
    print(json.dumps(payload))


if __name__ == "__main__":
    main()
