#!/usr/bin/env python3
"""Persistent Waybar spacer module for animated Notification Bell + Count overlay."""

import ctypes
import json
import os
import select
import signal
import socket
import subprocess
import sys

SPACER_SOCK = "/tmp/hypr-notif-spacer.sock"


def _set_pdeathsig() -> None:
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGTERM)
    except Exception:
        pass


def _initial_extra_width() -> int:
    try:
        raw = subprocess.check_output(["dunstctl", "count"], text=True, timeout=0.8)
        vals = {}
        for line in raw.splitlines():
            if ":" in line:
                k, v = line.split(":", 1)
                try:
                    vals[k.strip().lower()] = int(v.strip())
                except ValueError:
                    pass
        count = vals.get("history", 0) + vals.get("currently displayed", 0) + vals.get("waiting", 0)
        if count <= 0:
            return 0
        return 24 if count < 100 else 28
    except Exception:
        return 0


def emit(extra_w: int) -> bool:
    extra_w = max(0, min(28, int(extra_w)))
    payload = {"text": "\u200b", "class": ["notif-sp", f"w-{extra_w}"]}
    try:
        sys.stdout.write(json.dumps(payload) + "\n")
        sys.stdout.flush()
        return True
    except BrokenPipeError:
        return False


def main() -> int:
    _set_pdeathsig()
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)

    if os.path.exists(SPACER_SOCK):
        try:
            os.unlink(SPACER_SOCK)
        except OSError:
            pass

    srv = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    srv.bind(SPACER_SOCK)
    srv.setblocking(False)

    last_w = _initial_extra_width()
    if not emit(last_w):
        return 0

    try:
        while True:
            ready, _, _ = select.select([srv], [], [], 30.0)
            if not ready:
                continue
            latest = None
            while True:
                try:
                    data = srv.recv(64)
                    val = int(data.decode("utf-8", errors="ignore").strip())
                    latest = max(0, min(28, val))
                except (BlockingIOError, ValueError):
                    break
                except OSError:
                    break
            if latest is not None and latest != last_w:
                last_w = latest
                if not emit(last_w):
                    break
    except (KeyboardInterrupt, SystemExit):
        pass
    finally:
        try:
            srv.close()
        except OSError:
            pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
