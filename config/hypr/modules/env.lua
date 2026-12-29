-- Environment variables (coffebar base + Nvidia support for CachyOS)
local home = os.getenv("HOME") or "__HOME__"
local current_path = os.getenv("PATH") or "/usr/local/bin:/usr/bin:/bin"
hl.env("PATH", home .. "/.local/bin:" .. current_path)

-- System Language / Locale (US English)
hl.env("LANG", "en_US.UTF-8")
hl.env("LC_ALL", "en_US.UTF-8")

-- Default Terminal
hl.env("TERMINAL", "kitty")
hl.env("BROWSER", "firefox")

hl.env("XCURSOR_THEME", "capitaine-cursors")
hl.env("XCURSOR_SIZE", "24")
hl.env("DCONF_PROFILE", home .. "/.config/dconf/hyprland-cursor.profile")
hl.env("XDG_CURRENT_DESKTOP", "Hyprland")
hl.env("XDG_SESSION_TYPE", "wayland")
hl.env("XDG_SESSION_DESKTOP", "Hyprland")

-- Hybrid GPU (Intel iGPU primary compositing + NVIDIA RTX 2050 D3cold offload on demand)
hl.env("AQ_DRM_DEVICES", "/dev/dri/card1:/dev/dri/card0")
-- Hardware video decode on active Intel QuickSync (iHD) without waking dGPU or falling back to CPU
hl.env("LIBVA_DRIVER_NAME", "iHD")
-- Note: OpenGL offload uses `prime-run` (sets __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia);
-- Vulkan apps (e.g. Sober) auto-select RTX 2050 without forcing global GBM/GLX onto desktop apps.

-- Electron / Ozone Wayland
hl.env("NIXOS_OZONE_WL", "1")
hl.env("ELECTRON_OZONE_PLATFORM_HINT", "auto")

-- Qt & GTK Wayland
hl.env("QT_QPA_PLATFORM", "wayland;xcb")
hl.env("QT_QPA_PLATFORMTHEME", "gtk3")
hl.env("GDK_BACKEND", "wayland,x11,*")
-- Note: gtk-filechooser-path is scoped to xdg-desktop-portal-gtk.service drop-in so CEF/Electron apps (e.g. Spotify) never load/unload it.

-- Gamepad bridge: hide raw Twin USB (0810:*) from games so only virtual Xbox 360 pads appear
hl.env("SDL_GAMECONTROLLER_IGNORE_DEVICES", "0x0810/0x0001,0x0810/0x0002,0x0810/0x0003,0x0810/0xe301")
hl.env("PROTON_DISABLE_HIDRAW", "0x0810/0x0001,0x0810/0x0002,0x0810/0x0003,0x0810/0xe301")
-- Disable Proton Xalia so gamepads do not control Win32/WinForms UI (e.g. game settings/launchers)
hl.env("PROTON_USE_XALIA", "0")

hl.config({
    cursor = {
        enable_hyprcursor = false,
        sync_gsettings_theme = false,
        no_hardware_cursors = true,
    },
})
