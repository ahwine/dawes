# Optional: Flameshot v15.0.0 Copy-After-Save Patch

`flameshot-v15.0.0-copy-after-save.patch` adds a `copyAfterSave` option on top of upstream Flameshot `v15.0.0`:

- Pressing **Ctrl+S (Save)** writes the screenshot to disk and also copies the same image to the clipboard.
- **Ctrl+C (Copy)** is untouched: copy-only, never saves (`saveAfterCopy=false` in `config/flameshot/flameshot.ini`).
- The post-save copy is silent: on Wayland it is handed to `wl-copy`, which keeps serving the selection after the short-lived Flameshot process exits, so no extra "Capture saved to clipboard." notification appears — only the existing saved notification.
- Adds a `Copy image after save` checkbox in the General settings tab and the `copyAfterSave` key (default `false`).
- Makes Qt `LinguistTools` (`lrelease`) optional in the build so `qt6-tools` is not required; translations are then omitted (English fallback).

## Build & Install

```bash
./build.sh
```

or manually against upstream Flameshot `v15.0.0`:

```bash
git clone --depth 1 --branch v15.0.0 https://github.com/flameshot-org/flameshot.git
cd flameshot
git apply /path/to/flameshot-v15.0.0-copy-after-save.patch
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DUSE_LAUNCHER_ABSOLUTE_PATH=OFF -DUSE_WAYLAND_CLIPBOARD=ON \
    -DUSE_KDSINGLEAPPLICATION=ON -DUSE_BUNDLED_KDSINGLEAPPLICATION=OFF
ninja -C build -j"$(nproc)"
install -m 755 build/src/flameshot ~/.local/bin/flameshot
```

Requirements: `git`, `cmake`, `ninja`, `qt6-base`, `qt6-svg`, `kguiaddons`, `kdsingleapplication`, plus `wl-clipboard` (`wl-copy`) at runtime for the silent Wayland clipboard handoff.

## Usage Notes

- `~/.local/bin/flameshot` shadows `/usr/bin/flameshot` (pacman package stays untouched); `snipping-tool` launches `flameshot` via PATH, so it uses the patched build automatically.
- Enable the feature with `copyAfterSave=true` in `~/.config/flameshot/flameshot.ini` (already set in `config/flameshot/flameshot.ini`).
- If the Flameshot daemon was already running before the patched binary was installed, it keeps the old binary until restarted; the save-and-copy feature works either way because the post-save copy no longer goes through the daemon.
- Fallback: if `wl-copy` is missing or the session is not Wayland, the copy falls back to `FlameshotDaemon::copyToClipboard()` (copy still works, but the "Capture saved to clipboard." notification appears).
- Don't enable `saveAfterCopy=true` together with `copyAfterSave=true`: the daemon's copy path would save a second file.
- `useJpgForClipboard=true` makes the silent copy publish `image/jpeg` instead of `image/png`.
