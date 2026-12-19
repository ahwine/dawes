# Optional: GPU Environment Profiles

By default, `config/hypr/modules/env.lua` is completely GPU-agnostic. If your machine needs specific Wayland/DRM/VA-API variables, copy one of the profiles below to `~/.config/hypr/modules/local.lua`:

- `intel-nvidia-hybrid.lua` — Intel iGPU primary compositor + NVIDIA Optimus offload (`AQ_DRM_DEVICES`, `LIBVA_DRIVER_NAME=iHD`).
- `nvidia-only.lua` — Discrete NVIDIA desktop/laptop GPU.
- `amd.lua` — AMD Radeon GPU (`LIBVA_DRIVER_NAME=radeonsi`).
- `intel.lua` — Intel integrated GPU (`LIBVA_DRIVER_NAME=iHD`).

`hyprland.lua` automatically loads `~/.config/hypr/modules/local.lua` when present.
