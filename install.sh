#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BACKUP_DIR="$HOME/.dotfiles-backup-$(date +%Y%m%d-%H%M%S)"
NON_INTERACTIVE="${NON_INTERACTIVE:-0}"

info()  { printf '\033[1;37m[dotfiles]\033[0m %s\n' "$*"; }
warn()  { printf '\033[1;33m[warn]\033[0m %s\n' "$*"; }
error() { printf '\033[1;31m[error]\033[0m %s\n' "$*" >&2; }

backup_if_exists() {
    local target="$1"
    if [ -e "$target" ] || [ -L "$target" ]; then
        local rel="${target#"$HOME"/}"
        mkdir -p "$BACKUP_DIR/$(dirname "$rel")"
        mv "$target" "$BACKUP_DIR/$rel"
    fi
}

deploy_configs() {
    info "Deploying ~/.config files (existing configs backed up to $BACKUP_DIR)..."
    mkdir -p "$HOME/.config" "$HOME/.local/bin" "$HOME/.local/share/icons" "$HOME/Pictures/Wallpaper" "$HOME/Pictures/Screenshots"

    for item in "$REPO_DIR"/config/*; do
        local name
        name="$(basename "$item")"
        backup_if_exists "$HOME/.config/$name"
        cp -a "$item" "$HOME/.config/$name"
    done

    # Expand __HOME__ template markers in deployed configs
    while IFS= read -r -d '' file; do
        if grep -q "__HOME__" "$file" 2>/dev/null; then
            sed -i "s|__HOME__|$HOME|g" "$file"
        fi
    done < <(find "$HOME/.config" -type f -print0)

    # Compile cursor dconf profile if dconf is available
    if command -v dconf >/dev/null 2>&1 && [ -d "$HOME/.config/dconf/hyprland-cursor.d" ]; then
        dconf compile "$HOME/.config/dconf/hyprland-cursor.db" "$HOME/.config/dconf/hyprland-cursor.d" || true
    fi

    # Deploy home dotfiles (.zshrc, .p10k.zsh, .Xresources)
    for dot in .zshrc .p10k.zsh .Xresources; do
        if [ -f "$REPO_DIR/home/$dot" ]; then
            backup_if_exists "$HOME/$dot"
            cp -a "$REPO_DIR/home/$dot" "$HOME/$dot"
        fi
    done
}

deploy_assets() {
    info "Installing default wallpaper and monochrome icon theme..."
    if [ ! -f "$HOME/Pictures/Wallpaper/default.jpeg" ] && [ -f "$REPO_DIR/assets/wallpapers/default.jpeg" ]; then
        cp -a "$REPO_DIR/assets/wallpapers/default.jpeg" "$HOME/Pictures/Wallpaper/default.jpeg"
    fi
    if [ -d "$REPO_DIR/assets/icons/zunder-monochrome" ]; then
        rm -rf "$HOME/.local/share/icons/zunder-monochrome"
        cp -a "$REPO_DIR/assets/icons/zunder-monochrome" "$HOME/.local/share/icons/zunder-monochrome"
        command -v gtk-update-icon-cache >/dev/null 2>&1 && \
            gtk-update-icon-cache -f -t "$HOME/.local/share/icons/zunder-monochrome" 2>/dev/null || true
    fi
}

deploy_scripts() {
    info "Installing desktop shell daemons and scripts to ~/.local/bin..."
    mkdir -p "$HOME/.local/bin" "$HOME/.local/share/dbus-1/services"
    cp -a "$REPO_DIR"/scripts/* "$HOME/.local/bin/"
    chmod +x "$HOME/.local/bin"/*
    ln -sf thunar "$HOME/.local/bin/Thunar"
    for lo in lobase localc lodraw loffice loimpress lomath lowriter soffice; do
        ln -sf libreoffice "$HOME/.local/bin/$lo"
    done
    cat > "$HOME/.local/share/dbus-1/services/org.knopwob.dunst.service" <<EOF
[D-BUS Service]
Name=org.freedesktop.Notifications
Exec=/usr/bin/python3 $HOME/.local/bin/notif-popup-daemon
SystemdService=notif-popup-daemon.service
EOF
}

build_native_components() {
    info "Building native C modal triggers and LD_PRELOAD enhancements..."
    if ! command -v gcc >/dev/null 2>&1 || ! command -v make >/dev/null 2>&1; then
        warn "gcc/make not found. Install base-devel and re-run build step manually."
        return
    fi

    make -C "$REPO_DIR/src/modals" clean all install PREFIX="$HOME/.local/bin"
    make -C "$REPO_DIR/src/modals" clean

    if pkg-config --exists gtk+-3.0 2>/dev/null; then
        make -C "$REPO_DIR/src/thunar-diskbar" clean all install
        make -C "$REPO_DIR/src/thunar-diskbar" clean
        make -C "$REPO_DIR/src/gtk-filechooser-path" clean all install
        make -C "$REPO_DIR/src/gtk-filechooser-path" clean
    else
        warn "gtk+-3.0 dev headers missing; skipping thunar-diskbar & gtk-filechooser-path hooks."
    fi

    if pkg-config --exists gtk4 pango 2>/dev/null; then
        make -C "$REPO_DIR/src/zunder-block-cursor" clean all install LIBDIR="$HOME/.local/lib/zunder-block-cursor"
        make -C "$REPO_DIR/src/zunder-block-cursor" clean
    else
        warn "gtk4/pango dev headers missing; skipping zunder-block-cursor hook."
    fi
}

configure_gpu_profile() {
    [ "$NON_INTERACTIVE" = "1" ] && return
    local local_lua="$HOME/.config/hypr/modules/local.lua"
    [ -f "$local_lua" ] && return

    echo ""
    info "Optional GPU Profile (creates ~/.config/hypr/modules/local.lua):"
    echo "  1) Universal / Auto-detect (Recommended for most PCs)"
    echo "  2) Intel iGPU + NVIDIA Optimus Hybrid Laptop"
    echo "  3) Discrete NVIDIA GPU only"
    echo "  4) AMD Radeon GPU"
    echo "  5) Intel Integrated GPU"
    read -r -p "Select GPU profile [1-5, default 1]: " gpu_choice
    case "${gpu_choice:-1}" in
        2) cp "$REPO_DIR/optional/gpu-profiles/intel-nvidia-hybrid.lua" "$local_lua" ;;
        3) cp "$REPO_DIR/optional/gpu-profiles/nvidia-only.lua" "$local_lua" ;;
        4) cp "$REPO_DIR/optional/gpu-profiles/amd.lua" "$local_lua" ;;
        5) cp "$REPO_DIR/optional/gpu-profiles/intel.lua" "$local_lua" ;;
        *) info "Using universal auto-detected GPU defaults." ;;
    esac
}

configure_optional_modules() {
    [ "$NON_INTERACTIVE" = "1" ] && return

    echo ""
    read -r -p "Install optional Linuwu-Sense + DAMX configs (Acer Nitro/Predator laptops ONLY)? [y/N]: " ans_ls
    if [[ "${ans_ls:-N}" =~ ^[Yy]$ ]]; then
        "$REPO_DIR/optional/linuwu-sense/install-linuwu-sense.sh"
    fi

    echo ""
    read -r -p "Install optional hypr-powerd daemon (Intel + NVIDIA Optimus tuning; review limits first)? [y/N]: " ans_pw
    if [[ "${ans_pw:-N}" =~ ^[Yy]$ ]]; then
        install -m 755 "$REPO_DIR/optional/hypr-powerd/hypr-powerd" \
            "$REPO_DIR/optional/hypr-powerd/hypr-powerctl" \
            "$REPO_DIR/optional/hypr-powerd/hypr-power-setup" "$HOME/.local/bin/"
        info "Copied hypr-powerd helpers to ~/.local/bin. Review limits in optional/hypr-powerd/README.md before enabling the system service."
    fi
}

enable_user_services() {
    if command -v systemctl >/dev/null 2>&1; then
        info "Reloading systemd user daemon..."
        systemctl --user daemon-reload || true
        systemctl --user enable \
            hypr-gamma-daemon.service \
            clock-popover-daemon.service \
            control-center-daemon.service \
            notification-center-daemon.service \
            notif-popup-daemon.service \
            screen-recorder-daemon.service \
            power-menu-daemon.service \
            media-player-daemon.service \
            tray-bar-daemon.service \
            emoji-picker-daemon.service \
            display-osd.service \
            hypr-osd.service \
            flameshot.service \
            snip-bar-daemon.service \
            hyprpolkitagent.service \
            battery-monitor.service \
            device-monitor.service \
            bt-agent.service \
            udiskie.service \
            hypr-scale-sync.service \
            zunder.service \
            zunder-dismiss-notice.path 2>/dev/null || true
    fi
}

main() {
    info "Installing HyprLua Brutalist Dotfiles from $REPO_DIR"
    deploy_configs
    deploy_assets
    deploy_scripts
    build_native_components
    configure_gpu_profile
    configure_optional_modules
    enable_user_services

    echo ""
    info "Installation complete!"
    [ -d "$BACKUP_DIR" ] && info "Previous configs backed up at: $BACKUP_DIR"
    info "Log out and log into Hyprland (or run 'hyprctl reload') to apply all changes."
}

main "$@"
