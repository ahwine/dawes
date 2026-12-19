#!/usr/bin/env python3
"""Stream Waybar custom/media-info JSON lines from media-player-daemon socket."""

import os
import signal
import socket
import sys
import time

SOCK_PATH = "/tmp/hypr-media-bar.sock"
CACHE_FILE = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}", "hypr-media-bar-info.json")


def emit(line: str) -> None:
    if not line:
        return
    sys.stdout.write(line.rstrip("\n") + "\n")
    sys.stdout.flush()


def main() -> int:
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    if os.path.exists(CACHE_FILE):
        try:
            with open(CACHE_FILE) as f:
                emit(f.read().strip())
        except OSError:
            pass

    while True:
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
                s.connect(SOCK_PATH)
                buf = ""
                while True:
                    chunk = s.recv(4096)
                    if not chunk:
                        break
                    buf += chunk.decode("utf-8", errors="ignore")
                    while "\n" in buf:
                        line, buf = buf.split("\n", 1)
                        emit(line)
        except OSError:
            time.sleep(0.4)


if __name__ == "__main__":
    raise SystemExit(main())
