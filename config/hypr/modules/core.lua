-- Hyprland Core & Decoration (Monke-af Monochrome base model)
local ok_tc, theme_colors = pcall(require, "modules.theme_colors")
local active_border_col = (ok_tc and type(theme_colors) == "table" and theme_colors.active_border) or "rgba(ffffffee)"
local inactive_border_col = (ok_tc and type(theme_colors) == "table" and theme_colors.inactive_border) or "rgba(262626aa)"

hl.config({
	input = {
		kb_layout = "us",
		kb_variant = "",
		kb_model = "",
		kb_options = "",
		kb_rules = "",
		follow_mouse = 1,
		sensitivity = 0.0,
		accel_profile = "adaptive",
		natural_scroll = false,
		scroll_factor = 1.0,
		emulate_discrete_scroll = 2,
		touchpad = {
			natural_scroll = true,
			tap_button_map = "lrm",
			tap_to_click = true,
			tap_and_drag = true,
			clickfinger_behavior = true,
			disable_while_typing = true,
			scroll_factor = 0.75,
		},
	},

	gestures = {
		workspace_swipe_create_new = false,
		workspace_swipe_forever = false,
		workspace_swipe_distance = 250,
		workspace_swipe_invert = false,
		workspace_swipe_min_speed_to_force = 15,
		workspace_swipe_cancel_ratio = 0.3,
		workspace_swipe_direction_lock = false,
	},

	general = {
		gaps_in = 2,
		gaps_out = 2,
		border_size = 0,
		col = {
			active_border = active_border_col,
			inactive_border = inactive_border_col,
		},
		layout = "dwindle",
		resize_on_border = true,
		extend_border_grab_area = 15,
		hover_icon_on_border = true,
	},

	decoration = {
		rounding = 0,
		active_opacity = 1.0,
		inactive_opacity = 1.0,
		blur = {
			enabled = false,
			size = 6,
			passes = 2,
			new_optimizations = true,
		},
		shadow = {
			enabled = false,
			range = 6,
			render_power = 3,
			color = 0xee080808,
		},
	},

	animations = {
		enabled = true,
	},

	dwindle = {
		force_split = 0,
		preserve_split = true,
	},

	render = {
		direct_scanout = 0, -- Disabled: prevents fullscreen video/cursor freeze on pause/resume in XWayland/VLC
		new_render_scheduling = true,
		ctm_animation = false,
		cm_enabled = false,
	},

	cursor = {
		no_break_fs_vrr = true,
		inactive_timeout = 10,
	},

	misc = {
		disable_hyprland_logo = true,
		disable_splash_rendering = true,
		disable_autoreload = false,
		focus_on_activate = true,
		on_focus_under_fullscreen = 2, -- Auto-exit fullscreen/maximize when a new window opens or takes focus
		exit_window_retains_fullscreen = false,
		render_unfocused_fps = 10,
		animate_manual_resizes = false,
		animate_mouse_windowdragging = false,
		close_special_on_empty = true,
		disable_watchdog_warning = true,
		mouse_move_enables_dpms = true,
		key_press_enables_dpms = true,
	},

	xwayland = {
		force_zero_scaling = true,
	},

	debug = {
		vfr = true,
		damage_tracking = 2,
	},

	ecosystem = {
		no_update_news = true,
	},
})

-- Touchpad device configuration (PIXA3848:00 093A:3848 Touchpad - aligned with KDE Plasma)
local touchpad_state = io.open("/tmp/hypr-touchpad.state", "r")
local touchpad_enabled = true
if touchpad_state then
	touchpad_enabled = touchpad_state:read("*l") ~= "0"
	touchpad_state:close()
end
hl.device({
	name = "pixa3848:00-093a:3848-touchpad",
	enabled = touchpad_enabled,
	sensitivity = 0.0,
	accel_profile = "flat",
	natural_scroll = true,
	scroll_factor = 0.75,
	tap_to_click = true,
	tap_and_drag = true,
	clickfinger_behavior = true,
	disable_while_typing = true,
	tap_button_map = "lrm",
})

-- Node mouse pendamping controller touchpad (PIXA3848:00 093A:3848 Mouse)
hl.device({
	name = "pixa3848:00-093a:3848-mouse",
	sensitivity = 0.0,
	accel_profile = "adaptive",
	natural_scroll = false,
	scroll_factor = 1.0,
})

-- Prevent PlayStation DualShock 4 / DualSense built-in touchpads from moving the desktop cursor
local controller_touchpads = {
	"sony-interactive-entertainment-wireless-controller-touchpad",
	"sony-computer-entertainment-wireless-controller-touchpad",
	"wireless-controller-touchpad",
	"sony-interactive-entertainment-dualsense-wireless-controller-touchpad",
	"dualsense-wireless-controller-touchpad",
	"sony-interactive-entertainment-dualsense-edge-wireless-controller-touchpad",
	"dualsense-edge-wireless-controller-touchpad",
}
for _, pad in ipairs(controller_touchpads) do
	hl.device({
		name = pad,
		enabled = false,
	})
end

-- Touchpad Workspace Gestures (3 fingers & 4 fingers horizontal swipe)
hl.gesture({ fingers = 3, direction = "horizontal", action = "workspace" })
hl.gesture({ fingers = 4, direction = "horizontal", action = "workspace" })

-- Monke-af smooth curves & animations
hl.curve("smoothOut", {
	type = "bezier",
	points = {
		{0.22, 1},
		{0.36, 1},
	},
})

hl.animation({ leaf = "windows", enabled = true, speed = 4, bezier = "smoothOut" })
hl.animation({ leaf = "windowsIn", enabled = true, speed = 4, bezier = "smoothOut", style = "popin 85%" })
hl.animation({ leaf = "windowsOut", enabled = true, speed = 3, bezier = "smoothOut", style = "popin 85%" })
hl.animation({ leaf = "layersIn", enabled = true, speed = 4, bezier = "smoothOut", style = "popin 85%" })
hl.animation({ leaf = "layersOut", enabled = true, speed = 3, bezier = "smoothOut", style = "popin 85%" })
hl.animation({ leaf = "workspaces", enabled = true, speed = 4, bezier = "smoothOut", style = "fade" })
