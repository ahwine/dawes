#!/usr/bin/env python3
"""Waybar custom battery module: emits capacity text plus state and level classes for CSS SVG icons."""

import ctypes
import glob
import json
import os
import select
import signal
import socket
import subprocess
import sys

SYSFS_POWER = "/sys/class/power_supply"
RUNTIME_DIR = os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}"
BAT_WIDTH_FILE = os.path.join(RUNTIME_DIR, "hypr-battery-bar-width")
TRAY_SOCK = "/tmp/hypr-tray-bar.sock"


def _sync_tray_battery_width(is_charging: bool) -> None:
    width_px = 99 if is_charging else 82
    try:
        prev = ""
        if os.path.isfile(BAT_WIDTH_FILE):
            prev = open(BAT_WIDTH_FILE).read().strip()
        if prev != str(width_px):
            tmp = BAT_WIDTH_FILE + ".tmp"
            with open(tmp, "w") as f:
                f.write(str(width_px))
            os.replace(tmp, BAT_WIDTH_FILE)
            if os.path.exists(TRAY_SOCK):
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.settimeout(0.1)
                try:
                    s.connect(TRAY_SOCK)
                    s.sendall(b"reposition\n")
                finally:
                    s.close()
    except Exception:
        pass


def _read_str(path: str, default: str = "") -> str:
    try:
        with open(path) as f:
            return f.read().strip()
    except Exception:
        return default


def _read_int(path: str, default: int = 0) -> int:
    try:
        return int(_read_str(path, str(default)))
    except Exception:
        return default


def _find_battery_dir():
    bats = sorted(glob.glob(os.path.join(SYSFS_POWER, "BAT*")))
    return bats[0] if bats else None


def _is_ac_online() -> bool:
    for ac in sorted(glob.glob(os.path.join(SYSFS_POWER, "AC*"))):
        if _read_int(os.path.join(ac, "online")) == 1:
            return True
    return False


def _time_estimate(bat_name: str, charging: bool) -> str:
    try:
        out = subprocess.check_output(
            ["upower", "-i", f"/org/freedesktop/UPower/devices/battery_{bat_name}"],
            text=True,
            timeout=1.5,
        )
        key = "time to full:" if charging else "time to empty:"
        for line in out.splitlines():
            if line.strip().lower().startswith(key):
                return line.split(":", 1)[1].strip()
    except Exception:
        pass
    return ""


def build_payload(cap: int, is_charging: bool, status_label: str, time_str: str = "") -> dict:
    cap = max(0, min(100, int(cap)))

    if is_charging:
        classes = ["charging", f"pct-{cap}"]
        desc = f"{status_label} ({cap}%)"
    elif cap <= 10:
        classes = ["discharging", "critical", f"pct-{cap}"]
        desc = f"Critical Battery ({cap}%)"
    elif cap <= 20:
        classes = ["discharging", "warning", f"pct-{cap}"]
        desc = f"Low Battery ({cap}%)"
    else:
        classes = ["discharging", "normal", f"pct-{cap}"]
        desc = f"On Battery ({cap}%)"

    tooltip = [f"<b>{desc}</b>"]
    if time_str:
        tooltip.append(f"{'Full in' if is_charging else 'Remaining'}: {time_str}")
    tooltip.append("Click to open Control Center")

    return {
        "text": f"{cap}%",
        "tooltip": "\n".join(tooltip),
        "class": classes,
        "percentage": cap,
    }


def read_payload() -> dict:
    bat_dir = _find_battery_dir()
    if not bat_dir:
        return {"text": "--%", "tooltip": "<b>No battery detected</b>", "class": ["discharging", "pct-0"]}

    bat_name = os.path.basename(bat_dir)
    cap = _read_int(os.path.join(bat_dir, "capacity"))
    status = _read_str(os.path.join(bat_dir, "status"), "Unknown")
    ac = _is_ac_online()

    is_charging = status == "Charging" or (ac and status in ("Not charging", "Full", "Unknown"))
    if status == "Full":
        label = "Fully Charged"
    elif is_charging:
        label = "Charging"
    else:
        label = "Discharging"

    time_str = _time_estimate(bat_name, status == "Charging") if status != "Full" else ""
    return build_payload(cap, is_charging, label, time_str)


def emit(payload: dict) -> bool:
    try:
        _sync_tray_battery_width("charging" in (payload.get("class") or []))
        sys.stdout.write(json.dumps(payload) + "\n")
        sys.stdout.flush()
        return True
    except BrokenPipeError:
        return False


def _set_pdeathsig():
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGTERM)
    except Exception:
        pass


def main():
    if "--once" in sys.argv:
        emit(read_payload())
        return

    signal.signal(signal.SIGPIPE, signal.SIG_DFL)

    payload = read_payload()
    last_raw = json.dumps(payload, sort_keys=True)
    if not emit(payload):
        return

    mon = None
    try:
        mon = subprocess.Popen(
            ["upower", "--monitor"],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            preexec_fn=_set_pdeathsig,
        )
    except Exception:
        mon = None

    try:
        while True:
            if mon and mon.stdout:
                ready, _, _ = select.select([mon.stdout], [], [], 10.0)
                if ready and not mon.stdout.readline():
                    break
            else:
                select.select([], [], [], 5.0)

            payload = read_payload()
            raw = json.dumps(payload, sort_keys=True)
            if raw != last_raw:
                last_raw = raw
                if not emit(payload):
                    break
    except (KeyboardInterrupt, SystemExit):
        pass
    finally:
        if mon and mon.poll() is None:
            mon.terminate()
            try:
                mon.wait(timeout=1.0)
            except Exception:
                mon.kill()


if __name__ == "__main__":
    main()
