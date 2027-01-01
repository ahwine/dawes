-- Window rules
hl.window_rule({
	name = "ff-pip-float",
	match = { class = "^(firefox)$", title = "^(Picture-in-Picture)$" },
	float = true,
})
hl.window_rule({ name = "ff-pip-pin", match = { class = "^(firefox)$", title = "^(Picture-in-Picture)$" }, pin = true })

hl.window_rule({ name = "modal-open", match = { title = "^(Open)$" }, float = true, center = true, stay_focused = true, dim_around = true, border_size = 1 })
hl.window_rule({ name = "modal-choose-files", match = { title = "^(Choose Files)$" }, float = true, center = true, stay_focused = true, dim_around = true, border_size = 1 })
hl.window_rule({ name = "modal-save-as", match = { title = "^(Save As)$" }, float = true, center = true, stay_focused = true, dim_around = true, border_size = 1 })
hl.window_rule({ name = "pavucontrol-center", match = { class = "pavucontrol" }, center = true, float = true })

-- Native Wayland / XDG modal dialogs: always centered floating modal with dimmed parent & crisp 1px border
hl.window_rule({
	name = "xdg-modal-dialogs",
	match = { modal = true },
	float = true,
	center = true,
	stay_focused = true,
	dim_around = true,
	border_size = 1,
})

-- Thunar sub-dialogs & command popups (Rename, Bulk Rename, Create Folder/File, Delete confirm, Properties, Preferences, Configure)
-- Force centered modal overlay instead of opening a separate tiled window
hl.window_rule({
	name = "thunar-command-modals",
	match = {
		class = "^([Tt]hunar)$",
		-- Thunar changes its main title while navigating directories.
		title = "negative:.* - [Tt]hunar$",
		initial_title = "^(Rename.*|Bulk Rename.*|Create .*|New .*|Attention.*|Warning.*|Error.*|Question.*|Confirm.*|Replace .*|Delete .*|Empty Trash.*|Extract.*|Compress.*|Archive.*|Password.*|Enter Password.*|.*Properties|.*Preferences|Configure .*|Custom Actions.*|Select .*|Choose .*|Set Default.*|Open With.*|Edit .*|Folder Permissions.*|Permissions.*|About Thunar.*)$",
	},
	float = true,
	center = true,
	stay_focused = true,
	dim_around = true,
	border_size = 1,
})

-- Fallback dialog for Thunar operations started outside a file manager window.
hl.window_rule({
	name = "thunar-progress-window",
	match = {
		class = "^([Tt]hunar)$",
		title = "^File Operation Progress$",
	},
	float = true,
	stay_focused = false,
	dim_around = false,
	border_size = 1,
})

-- Thunar archive extraction / compression / progress dialogs (file-roller, xarchiver, engrampa, ark)
-- Keep archive windows floating and non-blocking so parent Thunar windows remain usable
hl.window_rule({
	name = "thunar-archive-modals",
	match = {
		class = "^(org\\.gnome\\.FileRoller|file-roller|xarchiver|engrampa|org\\.kde\\.ark)$",
	},
	float = true,
	stay_focused = false,
	dim_around = false,
	border_size = 1,
})

-- Discord Updater / OpenAsar Splash ONLY (strictly match updater/splash initial title, never the main window)
hl.window_rule({
	name = "discord-updater-splash",
	match = {
		class = "^(discord|Discord|updater_bootstrap)$",
		initial_title = "^(Discord Updater|OpenAsar.*)$",
	},
	float = true,
	center = true,
	size = "300 350",
})

-- Discord Main Window: always auto-tiled with clean gaps, never shrinks/floats on SUPER+F un-fullscreen
hl.window_rule({
	name = "discord-main-tile",
	match = {
		class = "^(discord|Discord)$",
		initial_title = "^( - Discord|.* - Discord)$",
	},
	tile = true,
	fullscreen_state = "0 0",
	sync_fullscreen = false,
	suppress_event = "maximize",
})

-- Flameshot Screenshot & Annotation Tool (highest visual priority: real fullscreen above bars/windows)
hl.window_rule({
	name = "flameshot-overlay",
	match = { class = "^(flameshot|org\\.flameshot\\.Flameshot)$" },
	float = true,
	fullscreen_state = "2 2",
	stay_focused = true,
	no_anim = true,
	no_blur = true,
	no_shadow = true,
	rounding = 0,
	border_size = 0,
	opaque = true,
})

local function get_logical_monitor_size()
	local ok, mons = pcall(hl.get_monitors)
	if ok and type(mons) == "table" then
		for _, m in ipairs(mons) do
			if m.focused or m.id == 0 then
				local sc = tonumber(m.scale) or 1.0
				if sc <= 0 then sc = 1.0 end
				local w = math.floor(((tonumber(m.width) or 1920) / sc) + 0.5)
				local h = math.floor(((tonumber(m.height) or 1080) / sc) + 0.5)
				return w, h
			end
		end
	end
	return 1920, 1080
end

local mon_lw, mon_lh = get_logical_monitor_size()
-- Match tiled window edges exactly: same distance as general.gaps_out (core.lua)
local panel_gap = 2
local panel_top_y = 30 + panel_gap
local right_panel_x = math.max(panel_gap, mon_lw - 404 - panel_gap)

-- Control Center Popover
hl.window_rule({
	name = "control-center-rule",
	match = { title = "^(Hyprland Control Center)$" },
	float = true,
	pin = true,
	size = "404 524",
	move = tostring(right_panel_x) .. " " .. tostring(panel_top_y),
	opaque = true,
})

-- Notification Center Popover (Super + N)
hl.window_rule({
	name = "notification-center-rule",
	match = { title = "^(Notification Center)$" },
	float = true,
	pin = true,
	size = "404 524",
	move = tostring(right_panel_x) .. " " .. tostring(panel_top_y),
	border_size = 0,
	opaque = true,
})

-- Screen Recorder Popover (Super + R, exact same window_rule + popin 85% animation as Notification Center)
hl.window_rule({
	name = "screen-recorder-rule",
	match = { title = "^(Screen Recorder)$" },
	float = true,
	pin = true,
	size = "404 788",
	move = tostring(right_panel_x) .. " " .. tostring(panel_top_y),
	border_size = 0,
	opaque = true,
})

-- Media Player Popover (aligned directly under Waybar left media module)
hl.window_rule({
	name = "media-player-rule",
	match = { title = "^(Media Player)$" },
	float = true,
	pin = true,
	size = "300 500",
	move = "166 " .. tostring(panel_top_y),
	border_size = 0,
	opaque = true,
})

-- Power Menu Modal
hl.window_rule({
	name = "power-menu-rule",
	match = { title = "^(Power Menu)$" },
	float = true,
	pin = true,
	center = true,
	size = "460 240",
	opaque = true,
})

-- Emoji Picker Popover (Super + .)
hl.window_rule({
	name = "emoji-picker-rule",
	match = { title = "^(Emoji Picker)$" },
	float = true,
	pin = true,
	center = true,
	size = "430 490",
	opaque = true,
})

-- Hyprland Keybindings Viewer (Launcher: bind / keybinds)
hl.window_rule({
	name = "hypr-keybindings-rule",
	match = { title = "^(Hyprland Keybindings)$" },
	float = true,
	center = true,
	size = "860 580",
	border_size = 0,
	opaque = true,
})

-- Display Switcher OSD (Fn + F7 / Super + P)
local disp_osd_x = math.max(panel_gap, mon_lw - 390 - panel_gap)
hl.window_rule({
	name = "display-switcher-rule",
	match = { title = "^(Display Switcher)$" },
	float = true,
	pin = true,
	size = "390 436",
	move = tostring(disp_osd_x) .. " " .. tostring(panel_top_y),
	opaque = true,
})

-- Polkit Authentication Modal
hl.window_rule({
	name = "polkit-auth-rule",
	match = { title = "^(Authentication Required)$" },
	float = true,
	pin = true,
	center = true,
	opaque = true,
})

-- Zunder window & layer rules
hl.window_rule({
	name = "zunder-settings",
	match = { title = "^zunder settings$" },
	float = true,
	size = "980 660",
	center = true,
})

-- Dynamic Workspaces (GNOME / macOS style):
-- Keep at most ONE trailing empty workspace after the highest occupied workspace (1..9).
-- When closing a window leaves an empty workspace before occupied ones, compact workspaces left.
function _G.get_occupied_workspaces()
	local wins_by_ws = {}
	local occupied = {}
	local seen = {}
	local all_wins = hl.get_windows() or {}
	for _, w in ipairs(all_wins) do
		local ws = w.workspace
		if not w.pinned and ws and not ws.special and ws.id and ws.id >= 1 and ws.id <= 9 then
			local id = ws.id
			if not seen[id] then
				seen[id] = true
				table.insert(occupied, id)
				wins_by_ws[id] = {}
			end
			table.insert(wins_by_ws[id], w)
		end
	end
	table.sort(occupied)
	return occupied, wins_by_ws
end

function _G.get_allowed_max_ws(occupied)
	if not occupied then
		occupied = _G.get_occupied_workspaces()
	end
	local highest = (#occupied > 0) and occupied[#occupied] or 0
	return math.min(9, math.max(1, highest + 1))
end

local function write_max_ws_state(max_ws)
	local rt = os.getenv("XDG_RUNTIME_DIR") or "/run/user/1000"
	local f = io.open(rt .. "/hypr-max-ws", "w")
	if f then
		f:write(tostring(max_ws) .. "\n")
		f:close()
	end
	hl.dispatch(hl.dsp.exec_cmd("pkill -RTMIN+13 waybar"))
end

local function apply_persistent_rules(max_ws)
	max_ws = math.min(9, math.max(1, max_ws))
	if _G._last_max_ws == max_ws then
		return
	end
	_G._last_max_ws = max_ws
	for i = 1, 9 do
		hl.workspace_rule({ workspace = tostring(i), persistent = (i <= max_ws) })
	end
	write_max_ws_state(max_ws)
end

function _G.sync_workspace_dots(target_hint)
	local occupied = _G.get_occupied_workspaces()
	local max_ws = _G.get_allowed_max_ws(occupied)
	apply_persistent_rules(max_ws)
end

function _G.compact_workspaces()
	if _G._compacting_ws then
		return
	end
	local occupied, wins_by_ws = _G.get_occupied_workspaces()
	local cur = hl.get_active_workspace()
	local cur_id = (cur and not cur.special and cur.id) or 1

	local has_gap = false
	for k, old_ws in ipairs(occupied) do
		if old_ws ~= k then
			has_gap = true
			break
		end
	end

	local new_max = math.min(9, math.max(1, #occupied + 1))
	local new_cur = nil
	local occ_before = 0
	for k, old_ws in ipairs(occupied) do
		if old_ws == cur_id then
			new_cur = k
			break
		elseif old_ws < cur_id then
			occ_before = occ_before + 1
		end
	end
	if not new_cur then
		new_cur = math.min(new_max, math.max(1, occ_before + 1))
	end

	if not has_gap and cur_id <= new_max then
		apply_persistent_rules(new_max)
		return
	end

	_G._compacting_ws = true
	-- Ensure destination IDs exist cleanly before shifting windows
	apply_persistent_rules(math.max(new_max, cur_id))

	for k, old_ws in ipairs(occupied) do
		if old_ws ~= k then
			for _, w in ipairs(wins_by_ws[old_ws] or {}) do
				hl.dispatch(hl.dsp.window.move({ workspace = k, follow = false, window = w }))
			end
		end
	end

	if new_cur ~= cur_id then
		hl.dispatch(hl.dsp.focus({ workspace = new_cur }))
	end
	apply_persistent_rules(new_max)
	_G._compacting_ws = false
end

local _compact_timer = nil
local function schedule_compact_workspaces()
	if _compact_timer then
		_compact_timer:set_enabled(false)
	end
	_compact_timer = hl.timer(function()
		_compact_timer = nil
		_G.compact_workspaces()
	end, { timeout = 50, type = "oneshot" })
end

-- Initial workspace persistence on startup/reload
_G.sync_workspace_dots()

hl.on("workspace.active", function(ws)
	if _G._compacting_ws then
		return
	end
	local wid = ws and (ws.id or (type(ws) == "table" and ws.id))
	local allowed_max = _G.get_allowed_max_ws()
	if wid and wid >= 1 and wid <= 9 and wid > allowed_max then
		hl.dispatch(hl.dsp.focus({ workspace = allowed_max }))
		return
	end
	_G.sync_workspace_dots(wid)
end)

function _G.exit_workspace_fullscreen(ws, exclude_win)
	if not ws or not ws.has_fullscreen or not ws.fullscreen_window then
		return false
	end
	local fs_win = ws.fullscreen_window
	if exclude_win and fs_win.address == exclude_win.address then
		return false
	end
	local mode = (fs_win.fullscreen == 1 or ws.fullscreen_mode == 1) and "maximized" or "fullscreen"
	hl.dispatch(hl.dsp.window.fullscreen({ action = "unset", mode = mode, window = fs_win }))
	return true
end

hl.on("window.open", function(win)
	if not _G._compacting_ws then
		_G.sync_workspace_dots()
	end
	if win and (win.class == "flameshot" or win.class == "org.flameshot.Flameshot") then
		-- Temporarily tuck any floating/pinned windows (Control Center, Notification Center, PiP, modals)
		-- into a hidden special workspace AFTER Flameshot has already captured the frame,
		-- so NOTHING can render above Flameshot or obstruct its selection border.
		local hidden = {}
		local win_addr = tostring(win.address or "")
		local active_ws = hl.get_active_workspace()
		local active_ws_id = (active_ws and active_ws.id) or (win.workspace and win.workspace.id) or 1
		_G._compacting_ws = true
		for _, w in ipairs(hl.get_windows() or {}) do
			local w_addr = tostring(w.address or "")
			local w_ws_id = w.workspace and w.workspace.id or nil
			local on_same_ws = w.pinned or (w_ws_id == active_ws_id)
			if w_addr ~= "" and w_addr ~= win_addr and (w.floating or w.pinned) and on_same_ws then
				local was_pinned = not not w.pinned
				table.insert(hidden, {
					addr = w_addr,
					ws = (w_ws_id and w_ws_id > 0) and w_ws_id or active_ws_id,
					pinned = was_pinned,
				})
				if was_pinned then
					hl.dispatch(hl.dsp.window.pin({ window = w }))
				end
				hl.dispatch(hl.dsp.window.move({ workspace = "special:flameshot_hide", follow = false, window = w }))
			end
		end
		_G._compacting_ws = false
		if #hidden > 0 then
			_G._flameshot_hidden = hidden
		end
		-- Suspend only transient notification popups while Flameshot is open; keep all user panels open!
		hl.dispatch(hl.dsp.exec_cmd("sh -c 'printf \"suspend\\n\" | socat -T0.05 - UNIX-CONNECT:/tmp/hypr-notif-popup.sock >/dev/null 2>&1'"))
		local act = hl.get_active_window()
		if not act or tostring(act.address or "") ~= win_addr then
			hl.dispatch(hl.dsp.focus({ window = win }))
		end
		hl.dispatch(hl.dsp.window.bring_to_top())
		if _G._flameshot_saved_cursor and _G._flameshot_saved_cursor.x and _G._flameshot_saved_cursor.y then
			hl.dispatch(hl.dsp.cursor.move({ x = math.floor(_G._flameshot_saved_cursor.x + 0.5), y = math.floor(_G._flameshot_saved_cursor.y + 0.5) }))
		end
		return
	end
	if win and win.class == "DivAcerManagerMax" and win.pid then
		for _, w in ipairs(hl.get_windows() or {}) do
			if w.class == "DivAcerManagerMax" and w.address ~= win.address and w.pid and w.pid ~= win.pid then
				hl.dispatch(hl.dsp.exec_cmd("kill -TERM " .. tostring(win.pid)))
				hl.dispatch(hl.dsp.exec_raw("focuswindow address:" .. tostring(w.address)))
				return
			end
		end
	end
	if win and not win.floating and not win.pinned then
		local ws = win.workspace
		if ws and not ws.special then
			local fs = ws.fullscreen_window
			local fs_cls = (fs and fs.class) and tostring(fs.class):lower() or ""
			local is_game_fs = fs_cls == "gamescope" or fs_cls:find("%.exe$") ~= nil or fs_cls:find("^steam_app_") ~= nil
			if not (is_game_fs and win.xwayland and (win.title == nil or win.title == "")) then
				_G.exit_workspace_fullscreen(ws, win)
			end
		end
	end
end)

hl.on("window.close", function(win)
	local cls = (win and win.class) and tostring(win.class) or ""
	if cls == "flameshot" or cls == "org.flameshot.Flameshot" then
		hl.dispatch(hl.dsp.exec_cmd("sh -c 'printf \"resume\\n\" | socat -T0.05 - UNIX-CONNECT:/tmp/hypr-notif-popup.sock >/dev/null 2>&1'"))
		if _G._flameshot_hidden then
			local to_restore = _G._flameshot_hidden
			_G._flameshot_hidden = nil
			_G._compacting_ws = true
			for _, item in ipairs(to_restore) do
				for _, w in ipairs(hl.get_windows() or {}) do
					if tostring(w.address or "") == item.addr then
						hl.dispatch(hl.dsp.window.move({ workspace = item.ws, follow = false, window = w }))
						if item.pinned and not w.pinned then
							hl.dispatch(hl.dsp.window.pin({ window = w }))
						end
						break
					end
				end
			end
			_G._compacting_ws = false
		end
		if _G._flameshot_restore_fs then
			local info = _G._flameshot_restore_fs
			_G._flameshot_restore_fs = nil
			hl.timer(function()
				for _, w in ipairs(hl.get_windows() or {}) do
					if w.address == info.addr and (not w.fullscreen or w.fullscreen == 0) then
						hl.dispatch(hl.dsp.window.fullscreen({ action = "set", mode = info.mode or "fullscreen", window = w }))
						break
					end
				end
			end, { timeout = 40, type = "oneshot" })
		end
		_G._flameshot_saved_cursor = nil
		if _G._flameshot_prev_nowarps ~= nil then
			local prev = _G._flameshot_prev_nowarps
			_G._flameshot_prev_nowarps = nil
			hl.config({ cursor = { no_warps = prev } })
		end
	end
	if not _G._compacting_ws then
		schedule_compact_workspaces()
	end
end)

hl.on("window.move_to_workspace", function()
	if not _G._compacting_ws then
		_G.sync_workspace_dots()
	end
end)

-- Div Acer Manager Max (DAMX)
hl.window_rule({
	name = "damx-window",
	match = { class = "^(DivAcerManagerMax)$" },
	float = true,
	center = true,
})

-- All Games (Gamescope, Wine/Proton & Native): launch windowed & auto-tiled; toggle fullscreen on SUPER + F
hl.window_rule({
	name = "games-windowed-tile",
	match = {
		class = "^(gamescope|steam_app_.*|.*\\.[Ee][Xx][Ee]|[Ss]o[Hh].*|[Ss]hip.*[Hh]arkinian.*|.*[Ee]idos.*|melonDS)$",
		modal = false,
	},
	tile = true,
	fullscreen_state = "0 0",
	sync_fullscreen = false,
	no_shortcuts_inhibit = true,
	decorate = false,
	border_size = 0,
	rounding = 0,
	no_blur = true,
	no_shadow = true,
	render_unfocused = true,
	opaque = true,
})

hl.window_rule({
	name = "games-native-title-tile",
	match = {
		title = "^(Ship of Harkinian.*|eidos.*|Pokemon .*)$",
		modal = false,
	},
	tile = true,
	fullscreen_state = "0 0",
	sync_fullscreen = false,
	no_shortcuts_inhibit = true,
	decorate = false,
	border_size = 0,
	rounding = 0,
	no_blur = true,
	no_shadow = true,
	render_unfocused = true,
	opaque = true,
})

-- Bluetuith TUI Bluetooth Manager
hl.window_rule({
	name = "bluetuith-window",
	match = { title = "^(bluetuith)$" },
	float = true,
	size = "640 420",
	center = true,
})

-- Waypaper Wallpaper Manager
hl.window_rule({
	name = "waypaper-window",
	match = { class = "^([Ww]aypaper)$" },
	float = true,
	size = "1020 640",
	center = true,
	opaque = true,
})

-- Kooha Screen Recorder
hl.window_rule({
	name = "kooha-recorder",
	match = { class = "^(io\\.github\\.seadve\\.Kooha)$" },
	float = true,
	center = true,
	opaque = true,
})

hl.layer_rule({
	name = "zunder-fade",
	match = { namespace = "^zunder$" },
	animation = "fade",
})

hl.layer_rule({
	name = "system-osd-row-transitions",
	match = { namespace = "^hypr-system-osd$" },
	no_anim = true,
})

hl.layer_rule({
	name = "clock-bar-instant",
	match = { namespace = "^hypr-clock-(bar|popover)$" },
	no_anim = true,
	blur = false,
})

hl.layer_rule({
	name = "tray-notif-instant",
	match = { namespace = "^hypr-(tray-bar|tray-menu|notif-bar|notif-popup|snip-bar|snip-freeform)$" },
	no_anim = true,
	blur = false,
})

hl.window_rule({
	name = "fix-xwayland-drags",
	match = { class = "^$", title = "^$", xwayland = true, float = true, fullscreen = false, pin = false },
	no_focus = true,
})

