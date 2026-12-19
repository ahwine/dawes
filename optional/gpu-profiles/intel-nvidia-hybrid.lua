-- Optional GPU profile: Intel iGPU primary + NVIDIA dGPU Optimus offload
-- Copy to ~/.config/hypr/modules/local.lua if your laptop uses Intel + NVIDIA hybrid graphics.
hl.env("AQ_DRM_DEVICES", "/dev/dri/card1:/dev/dri/card0")
hl.env("LIBVA_DRIVER_NAME", "iHD")
