#!/usr/bin/env bash
# Build upstream Flameshot v15.0.0 with the copy-after-save patch and install
# the resulting binary to ~/.local/bin/flameshot (takes precedence over
# /usr/bin/flameshot in PATH, so snipping-tool picks it up automatically).
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PATCH="$SCRIPT_DIR/flameshot-v15.0.0-copy-after-save.patch"
VERSION="v15.0.0"
SRC_URL="https://github.com/flameshot-org/flameshot.git"
WORK="${TMPDIR:-/tmp}/flameshot-build-$$"
PREFIX="${PREFIX:-$HOME/.local/bin}"

cleanup() { rm -rf "$WORK"; }
trap cleanup EXIT

for cmd in git cmake ninja; do
    if ! command -v "$cmd" >/dev/null 2>&1; then
        echo "error: '$cmd' not found (pacman -S git cmake ninja)" >&2
        exit 1
    fi
done

if ! command -v wl-copy >/dev/null 2>&1; then
    echo "warn: wl-copy not found (pacman -S wl-clipboard); post-save copy falls back to the daemon path and will show the copy notification" >&2
fi

mkdir -p "$WORK" "$PREFIX"

echo "[flameshot-patches] cloning Flameshot $VERSION ..."
git clone --depth 1 --branch "$VERSION" "$SRC_URL" "$WORK/src"

echo "[flameshot-patches] applying copy-after-save patch ..."
git -C "$WORK/src" apply --verbose "$PATCH"

echo "[flameshot-patches] configuring ..."
# Run from the clone so CMake's `git rev-parse --short HEAD` records the
# Flameshot commit, not whatever repo the caller happens to be in.
(cd "$WORK/src" && cmake -S . -B "$WORK/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DUSE_LAUNCHER_ABSOLUTE_PATH=OFF \
    -DUSE_WAYLAND_CLIPBOARD=ON \
    -DUSE_KDSINGLEAPPLICATION=ON \
    -DUSE_BUNDLED_KDSINGLEAPPLICATION=OFF)

echo "[flameshot-patches] building ..."
ninja -C "$WORK/build" -j"$(nproc)"

echo "[flameshot-patches] installing to $PREFIX/flameshot ..."
install -m 755 "$WORK/build/src/flameshot" "$PREFIX/flameshot"

echo "[flameshot-patches] done: $(command -v flameshot || echo "$PREFIX/flameshot")"
echo "[flameshot-patches] enable the behaviour with copyAfterSave=true in ~/.config/flameshot/flameshot.ini"
