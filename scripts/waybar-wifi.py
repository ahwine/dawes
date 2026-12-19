#!/usr/bin/env python3
import json
import subprocess

def read_wireless_signal(iface="wlan0") -> str:
    try:
        with open("/proc/net/wireless") as f:
            for line in f:
                if line.strip().startswith(iface + ":"):
                    parts = line.split()
                    if len(parts) >= 3:
                        link = float(parts[2].rstrip("."))
                        pct = max(0, min(100, int(round(link * 100.0 / 70.0))))
                        return f"{pct}%"
    except Exception:
        pass
    return "0%"

def _offline_payload(reason: str) -> dict:
    return {
        "text": "󰤭",
        "tooltip": f"<b>󰤭 Wi-Fi:</b> {reason}\nClick to open Wi-Fi settings",
        "class": "wifi-off",
    }

def main():
    try:
        with open("/sys/class/net/wlan0/operstate") as f:
            if f.read().strip() != "up":
                print(json.dumps(_offline_payload("Off / Disconnected")))
                return
    except OSError:
        print(json.dumps(_offline_payload("Unavailable")))
        return

    try:
        dev_out = subprocess.check_output(
            ["nmcli", "-t", "-f", "GENERAL.STATE,GENERAL.CONNECTION,GENERAL.HWADDR,IP4.ADDRESS,IP4.GATEWAY,IP4.DNS", "dev", "show", "wlan0"],
            text=True,
            timeout=2
        )
        data = {}
        for line in dev_out.splitlines():
            if ":" in line:
                k, v = line.split(":", 1)
                if k.strip() not in data:
                    data[k.strip()] = v.strip()

        connected_ssid = data.get("GENERAL.CONNECTION", "")
        if not connected_ssid or connected_ssid == "--":
            print(json.dumps(_offline_payload("Not connected")))
            return

        connected_sig = read_wireless_signal("wlan0")
        mac = data.get("GENERAL.HWADDR", "Unknown")
        ip = data.get("IP4.ADDRESS[1]", "Unknown")
        gw = data.get("IP4.GATEWAY", "Unknown")
        dns = data.get("IP4.DNS[1]", "Default (DHCP)")
        try:
            conn_status = subprocess.check_output(
                ["nmcli", "-t", "networking", "connectivity", "check"],
                text=True,
                timeout=2
            ).strip().lower()
        except Exception:
            try:
                conn_status = subprocess.check_output(
                    ["nmcli", "-t", "networking", "connectivity"],
                    text=True,
                    timeout=1
                ).strip().lower()
            except Exception:
                conn_status = ""
        portal_needed = (conn_status == "portal")
        no_internet = (conn_status in ("none", "limited"))

        tooltip_lines = [
            f"<b>󰤨 Wi-Fi Network:</b> {connected_ssid} ({connected_sig})",
            f"• <b>IP Address:</b> {ip}",
            f"• <b>Gateway:</b> {gw}",
            f"• <b>MAC Address:</b> {mac}",
            f"• <b>DNS Server:</b> {dns}"
        ]
        if portal_needed:
            tooltip_lines.append("• <b>Status:</b> Sign-in required (Captive Portal)")
            bar_text = "󰤩"
            bar_class = "wifi-portal"
        elif no_internet:
            tooltip_lines.append("• <b>Status:</b> No Internet")
            bar_text = "󰤫"
            bar_class = "wifi-no-internet"
        else:
            bar_text = "󰤨"
            bar_class = "wifi-connected"

        payload = {
            "text": bar_text,
            "tooltip": "\n".join(tooltip_lines),
            "class": bar_class
        }
        print(json.dumps(payload))
    except Exception:
        print(json.dumps(_offline_payload("Disconnected")))

if __name__ == "__main__":
    main()
