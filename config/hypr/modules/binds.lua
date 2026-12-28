local mainMod = "SUPER"
local localBin = (os.getenv("HOME") or "__HOME__") .. "/.local/bin"

-- Default Terminal (Kitty)
hl.bind(mainMod .. " + Q", hl.dsp.exec_cmd("kitty"))

-- Modal Coordinator & App Launcher (Tap Super directly: closes any open modal, or toggles launcher)
hl.bind(mainMod .. " + Super_L", hl.dsp.exec_cmd(localBin .. "/super-action"), { release = true })
hl.bind(mainMod .. " + Super_R", hl.dsp.exec_cmd(localBin .. "/super-action"), { release = true })
hl.bind(mainMod .. " + V", hl.dsp.exec_cmd(localBin .. "/zunder toggle 'clip '"))
hl.bind(mainMod .. " + period", hl.dsp.exec_cmd(localBin .. "/emoji-picker toggle"))

-- Applications & Tools
hl.bind(mainMod .. " + A", hl.dsp.exec_cmd(localBin .. "/control-center toggle"))
hl.bind(mainMod .. " + N", hl.dsp.exec_cmd(localBin .. "/notification-center toggle"))
hl.bind(mainMod .. " + B", hl.dsp.exec_cmd(localBin .. "/tray-toggle"))
hl.bind(mainMod .. " + X", hl.dsp.exec_cmd(localBin .. "/power-menu toggle"))
hl.bind(mainMod .. " + W", hl.dsp.exec_cmd(localBin .. "/waypaper-toggle"))
hl.bind(mainMod .. " + M", hl.dsp.exec_cmd(localBin .. "/subtui-toggle"))
hl.bind(mainMod .. " + SHIFT + M", hl.dsp.exec_cmd(localBin .. "/media-player toggle"))
hl.bind(mainMod .. " + E", hl.dsp.exec_cmd(localBin .. "/thunar"))
hl.bind(mainMod .. " + Z", hl.dsp.exec_cmd(localBin .. "/firefox"))
hl.bind(mainMod .. " + SHIFT + S", hl.dsp.exec_cmd(localBin .. "/snipping-tool"))
hl.bind("Print", hl.dsp.exec_cmd(localBin .. "/snipping-tool"))
hl.bind(mainMod .. " + R", hl.dsp.exec_cmd(localBin .. "/screen-recorder toggle"))
hl.bind(mainMod .. " + SHIFT + R", hl.dsp.exec_cmd(localBin .. "/screen-recorder toggle"))

-- Window Management (only spawn hypr-close-window for games/Wine/Lutris, keeping normal SUPER+C instant)
local function is_game_window_class(cls)
	local low = cls:lower()
	return low:sub(-4) == ".exe"
		or low:sub(1, 10) == "steam_app_"
		or low == "gamescope"
		or low:sub(1, 4) == "wine"
		or low:find("lutris", 1, true) ~= nil
end

local function close_active_window()
	local win = hl.get_active_window()
	local pid = (win and win.pid) and tostring(win.pid) or "-1"
	local cls = (win and win.class) and tostring(win.class):gsub("[^%w%._%-]", "_") or ""
	hl.dispatch(hl.dsp.window.close())
	if (pid ~= "-1" or cls ~= "") and is_game_window_class(cls) then
		hl.dispatch(hl.dsp.exec_cmd(localBin .. "/hypr-close-window " .. pid .. " " .. cls))
	end
end

hl.bind(mainMod .. " + C", close_active_window)
hl.bind(mainMod .. " + Space", hl.dsp.window.float({ action = "toggle" }))
hl.bind(mainMod .. " + F", function()
	local ws = hl.get_active_workspace()
	local win = hl.get_active_window()
	if _G.exit_workspace_fullscreen and _G.exit_workspace_fullscreen(ws) then
		return
	end
	if win and win.fullscreen and win.fullscreen ~= 0 then
		local mode = (win.fullscreen == 1) and "maximized" or "fullscreen"
		hl.dispatch(hl.dsp.window.fullscreen({ action = "unset", mode = mode, window = win }))
		return
	end
	hl.dispatch(hl.dsp.window.fullscreen_state({ internal = 2, client = 2, action = "set" }))
end)
-- In-Window Fullscreen (fullscreen inside the window's own tiled/floating box only; keeps other windows visible)
hl.bind(mainMod .. " + SHIFT + F", hl.dsp.exec_cmd(localBin .. "/hypr-window-fullscreen"))
hl.bind(mainMod .. " + ALT + P", hl.dsp.window.pseudo())
hl.bind(mainMod .. " + ALT + J", hl.dsp.layout("togglesplit"))

-- Move Active Window (Layout swap - Arrow keys)
hl.bind(mainMod .. " + SHIFT + left", hl.dsp.window.move({ direction = "left" }))
hl.bind(mainMod .. " + SHIFT + right", hl.dsp.window.move({ direction = "right" }))
hl.bind(mainMod .. " + SHIFT + up", hl.dsp.window.move({ direction = "up" }))
hl.bind(mainMod .. " + SHIFT + down", hl.dsp.window.move({ direction = "down" }))

-- Workspace Helpers (Dynamic: clamped strictly to 1 .. allowed_max)
local function clamp_ws(target_ws)
	local cur = hl.get_active_workspace()
	local cur_id = cur and cur.id or 1
	local allowed_max = _G.get_allowed_max_ws and _G.get_allowed_max_ws() or 9
	local target
	if target_ws == "+1" or target_ws == "m+1" or target_ws == "right" or target_ws == "next" then
		target = math.min(allowed_max, cur_id + 1)
	elseif target_ws == "-1" or target_ws == "m-1" or target_ws == "left" or target_ws == "prev" then
		target = math.max(1, cur_id - 1)
	else
		target = math.min(allowed_max, math.max(1, tonumber(target_ws) or cur_id))
	end
	return cur_id, target
end

local function move_window_and_follow(target_ws)
	return function()
		local cur_id, target = clamp_ws(target_ws)

		if target == cur_id then
			return
		end

		if _G.sync_workspace_dots then
			_G.sync_workspace_dots(target)
		end

		local win = hl.get_active_window()
		if win and win.address then
			hl.dispatch(hl.dsp.window.move({ workspace = target }))
		end
		hl.dispatch(hl.dsp.focus({ workspace = target }))
	end
end

local function move_window_silent(target_ws)
	return function()
		local cur_id, target = clamp_ws(target_ws)

		if target == cur_id then
			return
		end

		if _G.sync_workspace_dots then
			_G.sync_workspace_dots(target)
		end

		local win = hl.get_active_window()
		if win and win.address then
			hl.dispatch(hl.dsp.window.move({ workspace = target, follow = false, window = win }))
		end
	end
end

local function focus_workspace(direction)
	return function()
		local cur_id, target = clamp_ws(direction)

		if target ~= cur_id then
			if _G.sync_workspace_dots then
				_G.sync_workspace_dots(target)
			end
			hl.dispatch(hl.dsp.focus({ workspace = target }))
		end
	end
end

-- Workspaces 1-9 (Switch, Move & Follow, Move Silently)
for i = 1, 9 do
	local key = tostring(i)
	-- Switch viewport to workspace i
	hl.bind(mainMod .. " + " .. key, focus_workspace(i))
	-- Move active window to workspace i AND switch viewport there
	hl.bind(mainMod .. " + SHIFT + " .. key, move_window_and_follow(i))
	-- Move active window to workspace i SILENTLY (stay on current workspace)
	hl.bind(mainMod .. " + ALT + " .. key, move_window_silent(i))
end

-- Mouse window drag & resize (SUPER+SHIFT+LeftClick for easy 1-finger touchpad resize)
hl.bind(mainMod .. " + mouse:272", hl.dsp.window.drag(), { mouse = true })
hl.bind(mainMod .. " + mouse:273", hl.dsp.window.resize(), { mouse = true })
hl.bind(mainMod .. " + SHIFT + mouse:272", hl.dsp.window.resize(), { mouse = true })

-- Audio & Media keys
hl.bind("XF86AudioLowerVolume", hl.dsp.exec_cmd(localBin .. "/dunstvol.sh down"), { repeating = true })
hl.bind("XF86AudioRaiseVolume", hl.dsp.exec_cmd(localBin .. "/dunstvol.sh up"), { repeating = true })
hl.bind("XF86AudioMute", hl.dsp.exec_cmd(localBin .. "/dunstvol.sh mute"))
hl.bind("XF86AudioMicMute", hl.dsp.exec_cmd(localBin .. "/dunstmic.sh"))
hl.bind("XF86MonBrightnessUp", hl.dsp.exec_cmd(localBin .. "/dunstback.sh up"), { repeating = true })
hl.bind("XF86MonBrightnessDown", hl.dsp.exec_cmd(localBin .. "/dunstback.sh down"), { repeating = true })
hl.bind("XF86AudioPlay", hl.dsp.exec_cmd("playerctl play-pause"))
hl.bind("XF86AudioPrev", hl.dsp.exec_cmd("playerctl previous"))
hl.bind("XF86AudioNext", hl.dsp.exec_cmd("playerctl next"))

-- Read the compositor's lock state after XKB has processed the key edge.
for key, field in pairs({ Caps_Lock = "caps_lock", Num_Lock = "num_lock" }) do
    local function report_lock()
        hl.timer(function()
            for _, keyboard in ipairs(hl.get_devices()) do
                if keyboard.type == "keyboard" and keyboard.main and keyboard[field] ~= nil then
                    hl.dispatch(hl.dsp.event("osd-" .. field .. ":" .. (keyboard[field] and "1" or "0")))
                    return
                end
            end
        end, { timeout = 1, type = "oneshot" })
    end
    for _, release in ipairs({ false, true }) do
        hl.bind(key, report_lock, { release = release, non_consuming = true, locked = true, ignore_mods = true })
    end
end

-- Touchpad toggle (Fn + F10)
hl.bind("XF86TouchpadToggle", hl.dsp.exec_cmd(localBin .. "/touchpad-toggle"))
hl.bind("XF86TouchpadOn", hl.dsp.exec_cmd(localBin .. "/touchpad-toggle on"))
hl.bind("XF86TouchpadOff", hl.dsp.exec_cmd(localBin .. "/touchpad-toggle off"))

-- Airplane mode toggle & OSD (Fn + F9)
for _, key in ipairs({ "XF86RFKill", "XF86WLAN" }) do
    hl.bind(key, hl.dsp.exec_cmd("printf 'rfkill-key " .. key .. "\\n' | socat - UNIX-CONNECT:/tmp/hypr-control-center.sock >/dev/null 2>&1"), { non_consuming = true, locked = true })
end

-- Acer Nitro key (DAMX - Div Acer Manager Max)
hl.bind("XF86Launch1", hl.dsp.exec_cmd(localBin .. "/damx-toggle --nitro-key"))

-- Display Switcher OSD (Fn + F7 emits Super+P or XF86Display)
hl.bind(mainMod .. " + P", hl.dsp.exec_cmd(localBin .. "/display-osd toggle"))
hl.bind("XF86Display", hl.dsp.exec_cmd(localBin .. "/display-osd toggle"))
hl.bind("XF86Video", hl.dsp.exec_cmd(localBin .. "/display-osd toggle"))

-- Lock screen (Fn + F8 emits Super+L or XF86ScreenSaver/XF86LogOff)
hl.bind(mainMod .. " + L", hl.dsp.exec_cmd(localBin .. "/lock"))
hl.bind("XF86ScreenSaver", hl.dsp.exec_cmd(localBin .. "/lock"))
hl.bind("XF86LogOff", hl.dsp.exec_cmd(localBin .. "/lock"))
hl.bind("CONTROL + ALT + L", hl.dsp.exec_cmd(localBin .. "/lock"))

-- Resize Submap (moved to SUPER+ALT+R so SUPER+R opens Screen Recorder)
hl.bind(mainMod .. " + ALT + R", hl.dsp.submap("resize"))
hl.define_submap("resize", function()
	hl.bind("L", hl.dsp.window.resize({ x = 40, y = 0, relative = true }), { repeating = true })
	hl.bind("H", hl.dsp.window.resize({ x = -40, y = 0, relative = true }), { repeating = true })
	hl.bind("K", hl.dsp.window.resize({ x = 0, y = -40, relative = true }), { repeating = true })
	hl.bind("J", hl.dsp.window.resize({ x = 0, y = 40, relative = true }), { repeating = true })
	hl.bind("right", hl.dsp.window.resize({ x = 40, y = 0, relative = true }), { repeating = true })
	hl.bind("left", hl.dsp.window.resize({ x = -40, y = 0, relative = true }), { repeating = true })
	hl.bind("up", hl.dsp.window.resize({ x = 0, y = -40, relative = true }), { repeating = true })
	hl.bind("down", hl.dsp.window.resize({ x = 0, y = 40, relative = true }), { repeating = true })
	hl.bind("escape", hl.dsp.submap("reset"))
	hl.bind("Return", hl.dsp.submap("reset"))
	hl.bind(mainMod .. " + ALT + R", hl.dsp.submap("reset"))
end)

-- Logout Submap
hl.bind("SUPER + escape", hl.dsp.submap("logout"))
hl.on("keybinds.submap", function(name)
	if name == "logout" then
		hl.notification.create({
			text = "C - reload  |  E - exit  |  R - reboot  |  S - suspend  |  Shift+S - poweroff  |  L - lock",
			duration = 5000,
			color = "rgb(F5F5F5)",
			font_size = 16,
		})
	end
end)

hl.define_submap("logout", function()
	hl.bind("C", function()
		hl.dispatch(hl.dsp.submap("reset"))
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.exec_cmd("hyprctl reload"))
	end)
	hl.bind("E", function()
		hl.dispatch(hl.dsp.submap("reset"))
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.exit())
	end)
	hl.bind("S", function()
		hl.dispatch(hl.dsp.submap("reset"))
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.exec_cmd(localBin .. "/suspend"))
	end)
	hl.bind("R", function()
		hl.dispatch(hl.dsp.submap("reset"))
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.exec_cmd("systemctl reboot"))
	end)
	hl.bind("SHIFT + S", function()
		hl.dispatch(hl.dsp.submap("reset"))
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.exec_cmd("systemctl poweroff -i"))
	end)
	hl.bind("L", function()
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.exec_cmd(localBin .. "/lock"))
		hl.dispatch(hl.dsp.submap("reset"))
	end)
	hl.bind("escape", function()
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.submap("reset"))
	end)
	hl.bind("Return", function()
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.submap("reset"))
	end)
	hl.bind(mainMod .. " + escape", function()
		hl.dispatch(hl.dsp.exec_cmd("hyprctl dismissnotify"))
		hl.dispatch(hl.dsp.submap("reset"))
	end)
end)
