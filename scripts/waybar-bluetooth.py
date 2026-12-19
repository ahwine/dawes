#!/usr/bin/env python3
import glob
import json
import os
import subprocess

def is_bt_rfkill_blocked() -> bool:
    found = False
    for p in glob.glob("/sys/class/rfkill/rfkill*"):
        try:
            with open(os.path.join(p, "type")) as f:
                if f.read().strip() != "bluetooth":
                    continue
            found = True
            with open(os.path.join(p, "soft")) as f:
                if f.read().strip() == "0":
                    return False
        except OSError:
            continue
    return found

def _query_bluez_dbus():
    try:
        from gi.repository import Gio, GLib
        bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
        res = bus.call_sync(
            "org.bluez",
            "/",
            "org.freedesktop.DBus.ObjectManager",
            "GetManagedObjects",
            None,
            GLib.VariantType("(a{oa{sa{sv}}})"),
            Gio.DBusCallFlags.NONE,
            1500,
            None,
        )
        objs = res.unpack()[0]
        powered = False
        ctrl_name = "ACER"
        devices = []
        connected_macs = set()
        for ifs in objs.values():
            ad = ifs.get("org.bluez.Adapter1")
            if ad:
                if ad.get("Powered", False):
                    powered = True
                ctrl_name = str(ad.get("Alias") or ad.get("Name") or ctrl_name)
                continue
            dev = ifs.get("org.bluez.Device1")
            if dev and dev.get("Paired", False):
                mac = str(dev.get("Address") or "")
                name = str(dev.get("Alias") or dev.get("Name") or mac)
                devices.append((mac, name))
                if dev.get("Connected", False):
                    connected_macs.add(mac)
        return powered, ctrl_name, devices, connected_macs
    except Exception:
        return None


def _off_payload() -> dict:
    return {
        "text": "󰂲",
        "tooltip": "<b>󰂲 Bluetooth Status:</b> Off\nClick to open Bluetooth settings",
        "class": "bluetooth-off",
    }

def main():
    if is_bt_rfkill_blocked():
        print(json.dumps(_off_payload()))
        return

    try:
        dbus_state = _query_bluez_dbus()
        if dbus_state is not None:
            powered, ctrl_name, devices, connected_macs = dbus_state
            if not powered:
                print(json.dumps(_off_payload()))
                return
        else:
            out = subprocess.check_output(["bluetoothctl", "show"], text=True, stderr=subprocess.DEVNULL, timeout=2)
            if "Powered: yes" not in out:
                print(json.dumps(_off_payload()))
                return
            ctrl_name = "ACER"
            dev_out = subprocess.check_output(["bluetoothctl", "devices", "Paired"], text=True, stderr=subprocess.DEVNULL, timeout=2)
            devices = []
            for line in dev_out.splitlines():
                parts = line.split(" ", 2)
                if len(parts) >= 3:
                    devices.append((parts[1], parts[2]))
            connected_macs = set()
            if devices:
                connected_out = subprocess.check_output(["bluetoothctl", "devices", "Connected"], text=True, stderr=subprocess.DEVNULL, timeout=2)
                connected_macs = {line.split(" ", 2)[1] for line in connected_out.splitlines() if len(line.split(" ", 2)) >= 2}

        connected_name = None
        device_lines = []
        for mac, name in devices:
            if mac in connected_macs:
                connected_name = name
                device_lines.append(f"  ● <b>{name}</b> (Connected)")
            else:
                device_lines.append(f"  ○ {name}")

        text = "󰂱" if connected_name else "󰂯"

        tooltip_lines = [
            f"<b>󰂯 Bluetooth Status:</b> {f'Connected ({connected_name})' if connected_name else 'Active'}",
            f"• <b>Controller:</b> {ctrl_name} (Powered ON)",
            "─────────────────────────────",
            "<b>Paired Devices:</b>"
        ]
        if device_lines:
            tooltip_lines.extend(device_lines)
        else:
            tooltip_lines.append("  <i>No paired devices</i>")

        payload = {
            "text": text,
            "tooltip": "\n".join(tooltip_lines),
            "class": "bluetooth-connected" if connected_name else "bluetooth-on"
        }
        print(json.dumps(payload))
    except Exception:
        print(json.dumps(_off_payload()))

if __name__ == "__main__":
    main()
