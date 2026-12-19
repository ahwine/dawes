-- Optional GPU profile: Discrete NVIDIA GPU only
-- Copy to ~/.config/hypr/modules/local.lua
hl.env("LIBVA_DRIVER_NAME", "nvidia")
hl.env("GBM_BACKEND", "nvidia-drm")
hl.env("__GLX_VENDOR_LIBRARY_NAME", "nvidia")
