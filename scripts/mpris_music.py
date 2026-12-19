#!/usr/bin/env python3
"""MPRIS music discovery and strict audio-only (video-excluding) filter."""

import base64
import hashlib
import os
import re
import subprocess
import urllib.parse
import urllib.request
from pathlib import Path

from gi.repository import Gio, GLib

ART_CACHE_DIR = Path.home() / ".cache" / "media-player-art"

ALWAYS_MUSIC_PLAYERS = {
    "spotify",
    "ncspot",
    "spotifyd",
    "spotify_player",
    "strawberry",
    "clementine",
    "elisa",
    "amberol",
    "lollypop",
    "rhythmbox",
    "audacious",
    "cmus",
    "mpd",
    "mopidy",
    "navidrome",
    "feishin",
    "supersonic",
    "sonixd",
    "subtui",
    "musikcube",
    "deadbeef",
    "qmmp",
    "g4music",
    "kew",
    "nuclear",
    "ymuse",
    "harmonoid",
    "gapless",
}

BROWSER_PLAYERS = {
    "firefox",
    "firefox-esr",
    "chromium",
    "chrome",
    "google-chrome",
    "brave",
    "vivaldi",
    "opera",
    "zen",
    "librewolf",
    "floorp",
    "epiphany",
    "edge",
    "microsoft-edge",
    "plasma-browser-integration",
}

HYBRID_PLAYERS = {
    "mpv",
    "vlc",
    "celluloid",
    "haruna",
    "totem",
    "smplayer",
    "kodi",
    "dragon",
    "parole",
}

MUSIC_URL_HOSTS = (
    "music.youtube.com",
    "open.spotify.com",
    "soundcloud.com",
    "music.apple.com",
    "tidal.com",
    "listen.tidal.com",
    "deezer.com",
    "bandcamp.com",
    "music.amazon.",
    "qobuz.com",
    "play.qobuz.com",
    "mixcloud.com",
    "audius.co",
    "listenbrainz.org",
    "pandora.com",
    "music.yandex.",
)

VIDEO_URL_HOSTS = (
    "youtube.com",
    "www.youtube.com",
    "m.youtube.com",
    "youtu.be",
    "twitch.tv",
    "www.twitch.tv",
    "tiktok.com",
    "www.tiktok.com",
    "netflix.com",
    "www.netflix.com",
    "bilibili.com",
    "www.bilibili.com",
    "vimeo.com",
    "dailymotion.com",
    "instagram.com",
    "facebook.com",
    "x.com",
    "twitter.com",
    "reddit.com",
    "kick.com",
    "primevideo.com",
    "disneyplus.com",
    "crunchyroll.com",
)

AUDIO_EXTS = (
    ".mp3", ".flac", ".ogg", ".opus", ".m4a", ".wav", ".aac", ".alac", ".wma", ".ape", ".wv", ".aiff", ".oga"
)

VIDEO_EXTS = (
    ".mp4", ".mkv", ".webm", ".avi", ".mov", ".wmv", ".flv", ".ts", ".m4v", ".mpg", ".mpeg", ".3gp", ".ogv"
)


def _base_player_name(bus_name: str) -> str:
    short = bus_name.removeprefix("org.mpris.MediaPlayer2.")
    return short.split(".instance")[0].lower()


def _get_bus_props(bus: Gio.DBusConnection, bus_name: str, iface: str) -> dict:
    res = bus.call_sync(
        bus_name,
        "/org/mpris/MediaPlayer2",
        "org.freedesktop.DBus.Properties",
        "GetAll",
        GLib.Variant("(s)", (iface,)),
        GLib.VariantType("(a{sv})"),
        Gio.DBusCallFlags.NONE,
        400,
        None,
    )
    return res.unpack()[0]


def _classify_music(player: str, identity: str, meta: dict) -> tuple[bool, str, str]:
    """Return (is_music, display_source_name, platform_slug), strictly excluding video playback."""
    url = str(meta.get("xesam:url") or "").strip()
    title = str(meta.get("xesam:title") or "").strip()
    album = str(meta.get("xesam:album") or "").strip()
    trackid = str(meta.get("mpris:trackid") or "").strip()

    low_url = url.lower()
    low_title = title.lower()
    parsed = urllib.parse.urlparse(low_url) if low_url else None
    host = parsed.netloc.split(":")[0] if parsed else ""
    path = parsed.path if parsed else ""

    def _slug_from_player(p: str) -> str:
        if p in ("spotify", "ncspot", "spotifyd", "spotify_player"):
            return "spotify"
        if p in ("navidrome", "feishin", "supersonic", "sonixd", "subtui"):
            return "navidrome"
        if p in ("vlc",):
            return "vlc"
        return "generic"

    if player in ALWAYS_MUSIC_PLAYERS:
        return True, (identity or player).upper(), _slug_from_player(player)

    if player in BROWSER_PLAYERS:
        if any(path.endswith(ext) for ext in VIDEO_EXTS):
            return False, "", ""
        if any(path.endswith(ext) for ext in AUDIO_EXTS):
            return True, (identity or player).upper(), "generic"

        if host:
            if "music.youtube.com" in host:
                return True, "YOUTUBE MUSIC", "youtube-music"
            if "open.spotify.com" in host:
                return True, "SPOTIFY", "spotify"
            if "soundcloud.com" in host:
                return True, "SOUNDCLOUD", "soundcloud"
            if "music.apple.com" in host:
                return True, "APPLE MUSIC", "apple-music"
            if "bandcamp.com" in host:
                return True, "BANDCAMP", "bandcamp"
            if "tidal.com" in host:
                return True, "TIDAL", "tidal"
            if "deezer.com" in host:
                return True, "DEEZER", "deezer"
            if any(h in host for h in MUSIC_URL_HOSTS):
                return True, host.split(".")[0].upper(), "generic"
            if any(h == host or host.endswith("." + h) for h in VIDEO_URL_HOSTS):
                return False, "", ""
            return False, "", ""

        # Fallback when a browser omits xesam:url
        if low_title.endswith("youtube music") or "youtube music" in low_title:
            return True, "YOUTUBE MUSIC", "youtube-music"
        if album and not any(v in low_title for v in ("youtube", "twitch", "netflix", "tiktok")):
            return True, (identity or player).upper(), "generic"
        return False, "", ""

    if player in HYBRID_PLAYERS:
        if any(low_url.endswith(ext) or path.endswith(ext) for ext in VIDEO_EXTS):
            return False, "", ""
        if any(h == host or host.endswith("." + h) for h in VIDEO_URL_HOSTS if host):
            return False, "", ""
        if any(low_url.endswith(ext) or path.endswith(ext) for ext in AUDIO_EXTS):
            return True, (identity or player).upper(), _slug_from_player(player)
        if any(trackid.lower().endswith(ext) for ext in AUDIO_EXTS):
            return True, (identity or player).upper(), _slug_from_player(player)
        if album and not any(low_title.endswith(ext) for ext in VIDEO_EXTS):
            return True, (identity or player).upper(), _slug_from_player(player)
        return False, "", ""

    # Unknown custom player: allow unless it clearly carries a video URL/extension
    if any(path.endswith(ext) for ext in VIDEO_EXTS) or any(h == host for h in VIDEO_URL_HOSTS if host):
        return False, "", ""
    if title:
        return True, (identity or player).upper(), _slug_from_player(player)
    return False, "", ""


GENERIC_SITE_TITLES = {
    "",
    "youtube music",
    "soundcloud",
    "spotify",
    "spotify - web player",
    "spotify web player",
    "apple music",
    "music.apple.com",
    "bandcamp",
    "tidal",
    "deezer",
    "navidrome",
    "vlc",
    "mozilla firefox",
    "firefox",
    "unknown track",
}

_PLATFORM_SUFFIXES = (
    " | Listen online for free on SoundCloud",
    " - Listen online for free on SoundCloud",
    " - Listen on SoundCloud",
    " | SoundCloud",
    " - SoundCloud",
    " on SoundCloud",
    " | YouTube Music",
    " - YouTube Music",
    " | Spotify - Web Player",
    " - Spotify - Web Player",
    " | Spotify Web Player",
    " | Spotify",
    " - Spotify",
    " on Apple Music",
    " | Apple Music",
    " - Apple Music",
    " | Deezer",
    " - Deezer",
    " | TIDAL",
    " | Tidal",
    " | Bandcamp",
)


def is_generic_site_title(title: str, source: str = "") -> bool:
    low = (title or "").strip().lower()
    if not low or low in GENERIC_SITE_TITLES:
        return True
    if low.startswith("spotify - web player") or low.startswith("spotify web player"):
        return True
    src_low = (source or "").strip().lower()
    if src_low and low == src_low:
        return True
    if "listen online for free on soundcloud" in low or low.startswith("discover the top streamed"):
        return True
    return False


def _clean_artist_value(artist: str, source: str) -> str:
    a = artist.strip()
    if a.lower().endswith(" - topic") and len(a) > 8:
        a = a[:-8].strip()
    low = a.lower()
    if low in GENERIC_SITE_TITLES or low in ("youtube", "you tube", "soundcloud", "spotify"):
        return ""
    if source and low == source.strip().lower() and low in (
        "youtube music", "soundcloud", "spotify", "apple music", "deezer", "tidal", "bandcamp"
    ):
        return ""
    return a


def _clean_title_artist(title: str, artist: str, source: str, url: str, is_browser: bool = False) -> tuple[str, str]:
    t = title.strip()
    a = _clean_artist_value(artist, source)
    low_url = url.lower()

    if is_browser:
        t = re.sub(r"^[▶▸►•·\s]+", "", t).strip()

    stripped_sc = False
    for suffix in _PLATFORM_SUFFIXES:
        if t.lower().endswith(suffix.lower()):
            if "soundcloud" in suffix.lower():
                stripped_sc = True
            t = t[: -len(suffix)].strip()

    if (stripped_sc or "soundcloud.com" in low_url or source == "SOUNDCLOUD") and t.startswith("Stream "):
        t = t[len("Stream "):].strip()

    if not a:
        # Spotify Web title format: "Track - song and lyrics by Artist"
        marker = " - song and lyrics by "
        if marker in t.lower():
            idx = t.lower().rfind(marker)
            cand_t = t[:idx].strip()
            cand_a = _clean_artist_value(t[idx + len(marker):], source)
            if cand_t and cand_a:
                t, a = cand_t, cand_a
        elif is_browser and ("open.spotify.com" in low_url or source == "SPOTIFY"):
            # Spotify Web playing tab title fallback: "Track Title • Artist Name"
            for sep in (" • ", " · "):
                if sep in t:
                    cand_t, cand_a = t.split(sep, 1)
                    cand_t = cand_t.strip()
                    cand_a = _clean_artist_value(cand_a, source)
                    if cand_t and cand_a:
                        t, a = cand_t, cand_a
                        break
        elif ("soundcloud.com" in low_url or source == "SOUNDCLOUD") and " by " in t:
            cand_t, cand_a = t.rsplit(" by ", 1)
            cand_t = cand_t.strip()
            cand_a = _clean_artist_value(cand_a, source)
            if cand_t and cand_a and not cand_a.lower().startswith("http"):
                t, a = cand_t, cand_a

    return t, a


def _derive_art_url(meta: dict, url: str) -> str:
    art = str(meta.get("mpris:artUrl") or "").strip()
    if art:
        return art
    if "music.youtube.com" in url.lower():
        parsed = urllib.parse.urlparse(url)
        vid = urllib.parse.parse_qs(parsed.query).get("v", [""])[0]
        if vid and re.fullmatch(r"[A-Za-z0-9_-]{6,20}", vid):
            return f"https://i.ytimg.com/vi/{vid}/maxresdefault.jpg|https://i.ytimg.com/vi/{vid}/mqdefault.jpg"
    return ""


def art_cache_key(art_url: str) -> str:
    """Return a cache identity key that also detects in-place browser temp file overwrites."""
    if not art_url:
        return ""
    if art_url.startswith("file://"):
        local = urllib.parse.unquote(urllib.parse.urlparse(art_url).path)
        try:
            st = os.stat(local)
            return f"{art_url}@{st.st_mtime_ns}:{st.st_size}"
        except OSError:
            return art_url
    return art_url


def get_cached_art_path(art_url: str) -> str:
    """Resolve a local filesystem path for art_url, caching HTTP(S) and data:image covers."""
    if not art_url:
        return ""
    if "|" in art_url and not art_url.startswith("data:"):
        for candidate in art_url.split("|"):
            res = get_cached_art_path(candidate.strip())
            if res:
                return res
        return ""
    if art_url.startswith("file://"):
        local = urllib.parse.unquote(urllib.parse.urlparse(art_url).path)
        return local if os.path.isfile(local) else ""
    if os.path.isfile(art_url):
        return art_url
    if art_url.startswith("data:image/"):
        comma = art_url.find(",")
        if comma <= 0:
            return ""
        header = art_url[:comma].lower()
        payload = art_url[comma + 1 :]
        try:
            raw = base64.b64decode(payload) if ";base64" in header else urllib.parse.unquote_to_bytes(payload)
        except Exception:
            return ""
        if not raw or len(raw) > 4 * 1024 * 1024:
            return ""
        ART_CACHE_DIR.mkdir(parents=True, exist_ok=True)
        digest = hashlib.sha256(raw).hexdigest()[:24]
        cached = ART_CACHE_DIR / f"{digest}.img"
        if not (cached.exists() and cached.stat().st_size > 0):
            tmp = ART_CACHE_DIR / f"{digest}.tmp"
            try:
                tmp.write_bytes(raw)
                os.replace(tmp, cached)
            except OSError:
                return ""
        return str(cached)
    if not art_url.startswith(("http://", "https://")):
        return ""

    ART_CACHE_DIR.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256(art_url.encode("utf-8")).hexdigest()[:24]
    cached = ART_CACHE_DIR / f"{digest}.img"
    if cached.exists() and cached.stat().st_size > 0:
        return str(cached)

    tmp = ART_CACHE_DIR / f"{digest}.tmp"
    try:
        req = urllib.request.Request(art_url, headers={"User-Agent": "HyprMediaWidget/1.0"})
        with urllib.request.urlopen(req, timeout=2.5) as resp:
            data = resp.read(4 * 1024 * 1024)
        if data:
            tmp.write_bytes(data)
            os.replace(tmp, cached)
            return str(cached)
    except Exception:
        try:
            tmp.unlink(missing_ok=True)
        except Exception:
            pass
    return ""


def get_active_music(bus: Gio.DBusConnection | None = None) -> dict | None:
    """Return metadata for the highest-priority active music player, or None."""
    try:
        conn = bus or Gio.bus_get_sync(Gio.BusType.SESSION, None)
        names = conn.call_sync(
            "org.freedesktop.DBus",
            "/org/freedesktop/DBus",
            "org.freedesktop.DBus",
            "ListNames",
            None,
            GLib.VariantType("(as)"),
            Gio.DBusCallFlags.NONE,
            400,
            None,
        ).unpack()[0]
    except Exception:
        return None

    mpris_names = [n for n in names if n.startswith("org.mpris.MediaPlayer2.")]
    candidates = []

    for bus_name in mpris_names:
        player = _base_player_name(bus_name)
        try:
            player_props = _get_bus_props(conn, bus_name, "org.mpris.MediaPlayer2.Player")
        except Exception:
            continue

        status = str(player_props.get("PlaybackStatus") or "Stopped")
        if status not in ("Playing", "Paused"):
            continue

        meta = player_props.get("Metadata") or {}
        identity = ""
        desktop_entry = ""
        try:
            root_props = _get_bus_props(conn, bus_name, "org.mpris.MediaPlayer2")
            identity = str(root_props.get("Identity") or "")
            desktop_entry = str(root_props.get("DesktopEntry") or "")
        except Exception:
            pass

        is_music, source, platform = _classify_music(player, identity, meta)
        if not is_music:
            continue

        raw_title = str(meta.get("xesam:title") or "").strip()
        if not raw_title:
            continue

        artists = meta.get("xesam:artist") or []
        if isinstance(artists, (list, tuple)):
            raw_artist = ", ".join(str(x).strip() for x in artists if str(x).strip())
        else:
            raw_artist = str(artists).strip()

        url = str(meta.get("xesam:url") or "").strip()
        is_browser = player in BROWSER_PLAYERS
        title, artist = _clean_title_artist(raw_title, raw_artist, source, url, is_browser=is_browser)
        if not title:
            title = "Unknown Track"

        art_url = _derive_art_url(meta, url)
        length_us = int(meta.get("mpris:length") or 0)
        pos_us = int(player_props.get("Position") or 0)

        loop_val = player_props.get("LoopStatus")
        shuffle_val = player_props.get("Shuffle")

        rich_browser = 0
        if is_browser:
            rich_browser = (
                (2 if (artist and not is_generic_site_title(title, source)) else 0)
                + (1 if art_url else 0)
            )
        score = (
            2 if status == "Playing" else 1,
            1 if player in ALWAYS_MUSIC_PLAYERS else 0,
            rich_browser,
        )
        candidates.append((
            score,
            {
                "bus_name": bus_name,
                "player": player,
                "platform": platform,
                "source": source,
                "desktop_entry": desktop_entry or player,
                "status": status,
                "title": title,
                "artist": artist,
                "album": str(meta.get("xesam:album") or "").strip(),
                "url": url,
                "art_url": art_url,
                "length_sec": max(0.0, length_us / 1_000_000.0),
                "pos_sec": max(0.0, pos_us / 1_000_000.0),
                "can_next": bool(player_props.get("CanGoNext", True)),
                "can_prev": bool(player_props.get("CanGoPrevious", True)),
                "can_play": bool(player_props.get("CanPlay", True)),
                "can_pause": bool(player_props.get("CanPause", True)),
                "can_seek": bool(player_props.get("CanSeek", length_us > 0)),
                "loop_status": str(loop_val) if loop_val is not None else None,
                "shuffle": bool(shuffle_val) if shuffle_val is not None else None,
            },
        ))

    if not candidates:
        return None
    candidates.sort(key=lambda item: item[0], reverse=True)
    return candidates[0][1]


def format_mmss(seconds: float) -> str:
    total = max(0, int(seconds))
    mins, secs = divmod(total, 60)
    hours, mins = divmod(mins, 60)
    if hours > 0:
        return f"{hours}:{mins:02d}:{secs:02d}"
    return f"{mins:02d}:{secs:02d}"


def truncate_text(text: str, max_chars: int) -> str:
    if len(text) <= max_chars:
        return text
    return text[: max(1, max_chars - 3)].rstrip() + "..."


def dbus_player_call(bus: Gio.DBusConnection, bus_name: str, method: str, args=None) -> bool:
    try:
        bus.call_sync(
            bus_name,
            "/org/mpris/MediaPlayer2",
            "org.mpris.MediaPlayer2.Player",
            method,
            args,
            None,
            Gio.DBusCallFlags.NONE,
            500,
            None,
        )
        return True
    except Exception:
        return False


def dbus_player_set_prop(bus: Gio.DBusConnection, bus_name: str, prop: str, variant: GLib.Variant) -> bool:
    try:
        bus.call_sync(
            bus_name,
            "/org/mpris/MediaPlayer2",
            "org.freedesktop.DBus.Properties",
            "Set",
            GLib.Variant("(ssv)", ("org.mpris.MediaPlayer2.Player", prop, variant)),
            None,
            Gio.DBusCallFlags.NONE,
            500,
            None,
        )
        return True
    except Exception:
        return False


def make_platform_svg(slug: str, color: str, size: int = 16) -> str:
    """Return a crisp monochrome platform icon SVG for top bar or widget header."""
    if slug == "youtube-music":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24">'
            f'<defs><mask id="ytm"><rect width="24" height="24" fill="#fff"/>'
            f'<circle cx="12" cy="12" r="6.3" fill="none" stroke="#000" stroke-width="1.4"/>'
            f'<polygon points="10,8.5 16.2,12 10,15.5" fill="#000"/></mask></defs>'
            f'<circle cx="12" cy="12" r="10" fill="{color}" mask="url(#ytm)"/>'
            f'</svg>'
        )
    if slug == "spotify":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24">'
            f'<defs><mask id="spm"><rect width="24" height="24" fill="#fff"/>'
            f'<path d="M6.8 9.2c3.8-1.1 8-.9 10.9.8" fill="none" stroke="#000" stroke-width="2" stroke-linecap="round"/>'
            f'<path d="M7.6 12.6c3.1-.9 6.5-.7 8.9.6" fill="none" stroke="#000" stroke-width="1.8" stroke-linecap="round"/>'
            f'<path d="M8.5 15.8c2.3-.6 4.8-.5 6.7.4" fill="none" stroke="#000" stroke-width="1.6" stroke-linecap="round"/>'
            f'</mask></defs>'
            f'<circle cx="12" cy="12" r="10" fill="{color}" mask="url(#spm)"/>'
            f'</svg>'
        )
    if slug == "soundcloud":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24" fill="{color}">'
            f'<path d="M10.5 17h7.3a3.2 3.2 0 0 0 .3-6.4A4.7 4.7 0 0 0 9.5 8.8V17z"/>'
            f'<rect x="2.5" y="13" width="1.6" height="4"/>'
            f'<rect x="5" y="10.5" width="1.6" height="6.5"/>'
            f'<rect x="7.5" y="11.5" width="1.4" height="5.5"/>'
            f'</svg>'
        )
    if slug == "apple-music":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24" fill="{color}">'
            f'<path d="M9 17V6.5l10-2V15" fill="none" stroke="{color}" stroke-width="2.2" stroke-linecap="square"/>'
            f'<circle cx="7" cy="17.5" r="2.7"/><circle cx="17" cy="15.5" r="2.7"/>'
            f'</svg>'
        )
    if slug == "bandcamp":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24" fill="{color}">'
            f'<polygon points="2,17 7.5,7 22,7 16.5,17"/>'
            f'</svg>'
        )
    if slug == "tidal":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24" fill="{color}">'
            f'<polygon points="6,6 9,9 6,12 3,9"/><polygon points="12,6 15,9 12,12 9,9"/>'
            f'<polygon points="18,6 21,9 18,12 15,9"/><polygon points="12,12 15,15 12,18 9,15"/>'
            f'</svg>'
        )
    if slug == "deezer":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24" fill="{color}">'
            f'<rect x="3" y="15" width="3.5" height="3"/><rect x="7.8" y="12" width="3.5" height="6"/>'
            f'<rect x="12.6" y="9" width="3.5" height="9"/><rect x="17.4" y="6" width="3.5" height="12"/>'
            f'</svg>'
        )
    if slug == "navidrome":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24">'
            f'<circle cx="12" cy="12" r="9.5" fill="none" stroke="{color}" stroke-width="2"/>'
            f'<circle cx="12" cy="12" r="3.5" fill="{color}"/>'
            f'</svg>'
        )
    if slug == "vlc":
        return (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24" fill="{color}">'
            f'<polygon points="12,3 8.5,16 15.5,16"/><rect x="5" y="18" width="14" height="2.5"/>'
            f'</svg>'
        )
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 24 24" fill="{color}">'
        f'<rect x="14" y="4" width="3" height="13"/><rect x="17" y="4" width="4" height="4"/><rect x="8" y="14" width="6" height="6"/>'
        f'</svg>'
    )


def focus_player_window(player_info: dict) -> None:
    """Focus or raise the active music player's Hyprland window."""
    if not player_info:
        return
    bus_name = player_info.get("bus_name", "")
    try:
        bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        bus.call_sync(
            bus_name,
            "/org/mpris/MediaPlayer2",
            "org.mpris.MediaPlayer2",
            "Raise",
            None,
            None,
            Gio.DBusCallFlags.NONE,
            300,
            None,
        )
    except Exception:
        pass

    target = player_info.get("player", "")
    if not target:
        return
    try:
        clients = subprocess.check_output(["hyprctl", "-j", "clients"], text=True, timeout=1.0)
        import json
        for c in json.loads(clients):
            cls = str(c.get("class") or "").lower()
            title = str(c.get("title") or "").lower()
            if target in cls or (player_info.get("source") == "YOUTUBE MUSIC" and "youtube music" in title):
                addr = c.get("address")
                if addr:
                    subprocess.run(
                        ["hyprctl", "eval", f'hl.dispatch(hl.dsp.focus({{ window = "address:{addr}" }}))'],
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                        timeout=1.0,
                    )
                    return
    except Exception:
        pass
