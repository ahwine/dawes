from os.path import basename
from pathlib import Path
import re
import time

from kitty.fast_data_types import get_boss

STAMP_FILE = Path("/tmp/hypr-agent-notify.stamp")


def cli_key(argv):
    if not argv:
        return None
    name = basename(argv[0])
    if name in ("node", "nodejs") and len(argv) > 1:
        name = basename(argv[1])
    if name in ("codex", "codex.js", "codex-linux") or name.startswith("codex-x86_64-"):
        return "codex"
    if name in ("agy", "antigravity-cli"):
        return "antigravity"
    return None


def recent_hook_fired(agent_key: str) -> bool:
    try:
        raw = STAMP_FILE.read_text().strip()
        key, ts_str = raw.split(":", 1)
        return key == agent_key and (time.time() - float(ts_str)) < 5.0
    except Exception:
        return False


def plain_text(text: str) -> str:
    text = re.sub(r"```[\s\S]*?```", " ", text)
    text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", text)
    text = re.sub(r"(?m)^\s*#{1,6}\s+", "", text)
    text = text.replace("**", "").replace("__", "").replace("`", "")
    text = text.replace("—", "-").replace("–", "-")
    return " ".join(text.split())


def main(notification):
    sender = notification.application_name.lower().strip()
    key_map = {
        "codex": "codex",
        "agy": "antigravity",
        "antigravity": "antigravity",
        "antigravity cli": "antigravity",
    }
    agent_key = key_map.get(sender)
    if not agent_key and sender not in ("", "kitty"):
        return False

    window = get_boss().window_id_map.get(notification.channel_id) if not agent_key else None
    if window:
        for process in window.child.foreground_processes:
            agent_key = cli_key(process.get("cmdline"))
            if agent_key:
                break

    if agent_key:
        if recent_hook_fired(agent_key):
            return True
        label = "Codex" if agent_key == "codex" else "Antigravity"
        fallback_title = "Response Ready" if agent_key == "codex" else "Task Complete"
        notification.application_name = label

        lines = [ln.strip() for ln in notification.title.splitlines() if ln.strip()]
        title = " ".join(lines)
        body = notification.body.strip()
        if not body:
            if len(lines) > 1 and len(lines[0]) <= 36:
                title, body = lines[0], " ".join(lines[1:])
            else:
                title, body = fallback_title, title
        notification.title = plain_text(title) or fallback_title
        cleaned_body = plain_text(body)
        if len(cleaned_body) > 56:
            cleaned_body = cleaned_body[:56].rsplit(" ", 1)[0].rstrip(" ,.:;-") + "..."
        notification.body = cleaned_body or fallback_title
    else:
        notification.title = plain_text(notification.title)
        notification.body = plain_text(notification.body)
    return False
