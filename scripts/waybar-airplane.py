#!/usr/bin/env python3
import glob
import json
import os

STATE_FILE = os.path.expanduser("~/.config/hypr/control-center-state.json")


def is_rfkill_all_blocked() -> bool:
    has_wlan = False
    has_bt = False
    wlan_blocked = True
    bt_blocked = True
    for p in glob.glob("/sys/class/rfkill/rfkill*"):
        try:
            with open(os.path.join(p, "type")) as f:
                rtype = f.read().strip()
            with open(os.path.join(p, "soft")) as f:
                soft = f.read().strip() == "1"
            try:
                with open(os.path.join(p, "hard")) as f:
                    hard = f.read().strip() == "1"
            except OSError:
                hard = False
            blocked = soft or hard
            if rtype == "wlan":
                has_wlan = True
                if not blocked:
                    wlan_blocked = False
            elif rtype == "bluetooth":
                has_bt = True
                if not blocked:
                    bt_blocked = False
        except OSError:
            continue
    return (wlan_blocked and bt_blocked) if (has_wlan or has_bt) else False


def is_airplane_mode() -> bool:
    try:
        with open(STATE_FILE, "r") as f:
            data = json.load(f)
        if bool(data.get("airplane", {}).get("enabled", False)):
            return True
    except Exception:
        pass
    return is_rfkill_all_blocked()


def main():
    if is_airplane_mode():
        rfkill_all = is_rfkill_all_blocked()
        desc = (
            "All wireless radios (Wi-Fi & Bluetooth) are disabled."
            if rfkill_all
            else "Airplane Mode is active (Wi-Fi/Bluetooth enabled manually)."
        )
        payload = {
            "text": "󰀝",
            "tooltip": f"<b>󰀝 Airplane Mode: ON</b>\n{desc}\nClick to disable • Right-click for Control Center",
            "class": "airplane-active",
        }
    else:
        payload = {
            "text": "󰀞",
            "tooltip": "<b>󰀞 Airplane Mode: OFF</b>\nWireless radios enabled\nClick to enable • Right-click for Control Center",
            "class": "airplane-inactive",
        }
    print(json.dumps(payload))


if __name__ == "__main__":
    main()
