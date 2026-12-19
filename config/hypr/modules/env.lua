-- Universal Wayland & Hyprland environment variables
-- Hardware-specific GPU profiles can be added to ~/.config/hypr/modules/local.lua
local home = os.getenv("HOME") or ""
local current_path = os.getenv("PATH") or "/usr/local/bin:/usr/bin:/bin"
if home ~= "" then
    hl.env("PATH", home .. "/.local/bin:" .. current_path)
    hl.env("DCONF_PROFILE", home .. "/.config/dconf/hyprland-cursor.profile")
end

-- System Locale
hl.env("LANG", "en_US.UTF-8")
hl.env("LC_ALL", "en_US.UTF-8")

-- Default Applications
hl.env("TERMINAL", "kitty")
hl.env("BROWSER", "firefox")

-- Cursor & Session Identity
hl.env("XCURSOR_THEME", "capitaine-cursors")
hl.env("XCURSOR_SIZE", "24")
hl.env("XDG_CURRENT_DESKTOP", "Hyprland")
hl.env("XDG_SESSION_TYPE", "wayland")
hl.env("XDG_SESSION_DESKTOP", "Hyprland")

-- Electron / Ozone Wayland
hl.env("NIXOS_OZONE_WL", "1")
hl.env("ELECTRON_OZONE_PLATFORM_HINT", "auto")

-- Qt & GTK Wayland
hl.env("QT_QPA_PLATFORM", "wayland;xcb")
hl.env("QT_QPA_PLATFORMTHEME", "gtk3")
hl.env("GDK_BACKEND", "wayland,x11,*")
