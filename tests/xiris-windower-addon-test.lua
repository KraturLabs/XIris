-- Offline test of addons/windower/xiris (no game, no Windower): luajit tests\xiris-windower-addon-test.lua
-- A stand-in Windower (events, one text box, its paths) and a stand-in renderer behind look-command.txt in its own folder
-- (XIRIS_DIR), as src/native/command_file.hpp and look_settings.cpp answer it (its grammar is look_apply_command's, for what the panel
-- sends). Checks the tabs, every kind of row, greyed rows and notes, checks that are never saved, what this machine
-- cannot do, sending one command at a time, saving and the next start, the mouse kept from the game over the panel, and
-- that nothing is ever written to the chat.
local root = (arg and arg[0] or ''):match('^(.*)[\\/]tests[\\/]') or '.'
local tests = 0
local function check(ok, what) tests = tests + 1; if not ok then error('FAIL: ' .. what, 2) end end
local tmp = (os.getenv('TEMP') or '.') .. '\\xiris-windower-test-' .. tostring(os.time()) .. '-' .. tostring(math.random(100000))
os.execute('rmdir /s /q "' .. tmp .. '" >nul 2>nul')   -- (the name can repeat within a second; a failed run leaves its folder)
for _, d in ipairs({ '\\addon', '\\windower', '\\renderer' }) do os.execute('mkdir "' .. tmp .. d .. '" >nul 2>nul') end
local WINDOWER = tmp .. '\\windower\\'   -- (Windower's own paths end in a backslash)
local RENDERER = tmp .. '\\renderer\\'   -- d3d8.dll's folder (beside pol.exe, a server's loader): XIRIS_DIR
local ROWS = root .. '/addons/windower/xiris/xiris_rows.lua'
local R = dofile(ROWS)
local function exists(path) local f = io.open(path, 'r'); if f then f:close(); return true end return false end
local function read(path) local f = io.open(path, 'r'); if not f then return '' end local s = f:read('*a'); f:close(); return s end
-- Saved per character: Zulu's file, unless another is named.
local function char_file(name) return tmp .. '\\addon\\data\\characters\\' .. (name or 'Zulu') .. '.txt' end
local function saved(name) return read(char_file(name)) end
local function has(list, item) for _, v in ipairs(list) do if v == item then return true end end return false end

-- The renderer: its start values and what this machine can do.
local START = { ready = '1', look = '1', preset = '2', preset_keys = 'sun,detail,sun_cutouts,sun_soft,sun_bounce,lamps_own,lamps_all,ao,ao_bodies,shafts,traced_bounces,traced_lamps,lamp_size,lamps_far,vr_edge', world = '100', vsync = '0', fps_limit = '1', fps_background = '0', cutscene_speed = '1', framegen = '0', state_timing = 'on', state_smooth = '44 of 44',
    detail = '1', aniso = '1', sharpen = '0.300', dlss = '1', cel = '0', cel_outline = '0.800', cel_width = '2.500',
    cel_detail = '0.700', cel_fade = '40.000', cel_shade = '0.500', cel_tones = '3.000',
    vr_dlss = '3', vr_edge = '35.000', sun = '1', sun_own = '1', sun_cutouts = '1', sun_characters = '1', sun_bounce = '1',
    bounce_ours = '1', lamps_own = '1', lamps_marked = '1', ao = '1', ao_strength = '0.600', shafts = '1', shaft_strength = '0.500',
    sun_darkness = '0.300', sun_characters_shade = '0.200', min_light = '0.750', sun_tilt = '15.000', night = '0.500',
    mist = '0.000', traced = '0', traced_bounces = '1', traced_shine = '0.000', traced_rough = '0.350', spell_light = '1.000',
    sun_tuning = '1', scenery_paint = '1', characters_ambient = '1', sun_stage = '0', sun_hour = '12.000', sun_run = '0', sun_day_minutes = '1.000', view = '0', eyes = '0', state_vr = '0', state_rt = 'yes',
    state_dlss_available = 'yes', state_dlss = 'on' }
-- look_apply_command's grammar for what the panel sends; anything else is refused (0).
local FLAGS = { vsync = 'vsync', spacewarp = 'vr_spacewarp', detail = 'detail', aniso = 'aniso', sun = 'sun', traced = 'traced', lamps = 'lamps_own', ao = 'ao',
    shafts = 'shafts', eyes = 'eyes', ['dlss effects'] = 'dlss_effects', ['sun cutouts'] = 'sun_cutouts',
    ['sun characters'] = 'sun_characters', ['sun pixel'] = 'bodies_pixel', ['sun own'] = 'sun_own', ['sun layers'] = 'sun_layers', ['sun gamelayers'] = 'sun_layers_drawn',
    ['sun everything'] = 'sun_all', ['sun soft'] = 'sun_soft', ['sun horizon'] = 'sun_horizon', ['sun bounce'] = 'sun_bounce',
    ['sun tuning'] = 'sun_tuning', ['sun paint'] = 'scenery_paint', ['sun charambient'] = 'characters_ambient',
    ['sun gearshine'] = 'gear_shine', ['sun stage'] = 'sun_stage', ['sun run'] = 'sun_run', ['bounce lamps'] = 'bounce_lamps', ['bounce ours'] = 'bounce_ours', ['ao bodies'] = 'ao_bodies',
    ['ao view'] = 'ao_view', ['lamps place'] = 'lamps_place', ['lamps add'] = 'lamps_add', ['lamps balls'] = 'lamps_balls',
    ['traced mapscheck'] = 'material_check', ['bounce caves'] = 'bounce_caves', glows = 'glows', ['glows still'] = 'glows_still', ['glows lamps'] = 'lamp_halos',
    ['lamps body'] = 'lamps_body', ['lamps single'] = 'lamps_single', ['lamps plants'] = 'lamps_plants',
    ['lamps crystals'] = 'lamps_crystals', ['lamps windows'] = 'lamps_windows', ['lamps all'] = 'lamps_all',
    ['lamps indoors'] = 'lamps_indoors', ['lamps characters'] = 'lamps_marked', ['traced dome'] = 'traced_dome', ['traced regen'] = 'traced_regen',
    ['traced surfaces'] = 'traced_surfaces', ['traced screen'] = 'traced_screen', cel = 'cel' }
local NUMBERS = { ['bounce floor'] = { 'bounce_floor', 0, 1 }, ['sun strength'] = { 'sun_strength', 0, 1 },
    ['lamps indoorlight'] = { 'lamps_indoor_light', 0, 1 }, sharpen = { 'sharpen', 0, 1 }, night = { 'night', 0, 1 }, mist = { 'mist', 0, 1 }, ['vr edge'] = { 'vr_edge', 0, 60 },
    ['sun plantself'] = { 'plant_self', 0, 1 }, ['sun rocksoft'] = { 'rock_soft', 0, 1 }, ['sun size'] = { 'sun_size', 0.1, 2 },
    ['sun fadeheight'] = { 'sun_horizon_height', 2, 30 }, ['sun tilt'] = { 'sun_tilt', -45, 45 }, ['sun hour'] = { 'sun_hour', 0, 24 }, ['sun daylength'] = { 'sun_day_minutes', 0.25, 10 },
    ['sun darkness'] = { 'sun_darkness', -1, 1 }, ['sun characters shade'] = { 'sun_characters_shade', 0, 1 },
    ['sun paintshade'] = { 'paint_shade', 0, 1 }, ['bounce strength'] = { 'bounce_strength', 0, 3 }, ['bounce sky'] = { 'bounce_sky', 0, 3 },
    ['bounce back'] = { 'bounce_back', 0, 1 }, ['bounce colour'] = { 'bounce_colour', 0, 1 }, ['bounce speed'] = { 'bounce_speed', 0.05, 1 },
    ['bounce lampstrength'] = { 'bounce_lamp_strength', 0, 3 }, ['bounce fill'] = { 'bounce_fill', 0, 3 },
    ['bounce minimum'] = { 'min_light', 0, 3 }, ['bounce glowing'] = { 'glow_light', 0, 1 }, ['ao strength'] = { 'ao_strength', 0, 1 },
    ['ao radius'] = { 'ao_radius', 0.25, 4 }, ['lamps strength'] = { 'lamp_strength', 0, 3 }, ['lamps reach'] = { 'lamp_reach', 1, 4 },
    ['lamps size'] = { 'lamp_size', 0, 1 }, ['lamps far'] = { 'lamps_far', 1, 5 }, ['lamps spells'] = { 'spell_light', 0, 3 }, ['lamps spellreach'] = { 'spell_reach', 3, 15 },
    ['lamps halos'] = { 'halos', 0, 1 }, ['traced bounces'] = { 'traced_bounces', 1, 3, true },
    ['traced characters'] = { 'traced_characters', 0.5, 3 }, ['traced lamps'] = { 'traced_lamps', 0, 2, true },
    ['traced sky'] = { 'traced_sky', 0, 1 }, ['traced shine'] = { 'traced_shine', 0, 1 }, ['traced rough'] = { 'traced_rough', 0.05, 1 },
    ['traced water'] = { 'traced_water', 0, 1 }, ['traced maps'] = { 'material_maps', 0, 3 },
    ['shafts strength'] = { 'shaft_strength', 0, 2 }, ['shafts fog'] = { 'air_fog', 0, 1 },
    ['shafts streaks'] = { 'streaks', 0, 1 }, ['cel outline'] = { 'cel_outline', 0, 1 }, ['cel width'] = { 'cel_width', 0.5, 4 },
    ['cel detail'] = { 'cel_detail', 0, 1 }, ['cel fade'] = { 'cel_fade', 0, 200 }, ['cel shade'] = { 'cel_shade', 0, 1 },
    ['cel tones'] = { 'cel_tones', 2, 8 } }
local MODES = { off = 0, dlaa = 1, quality = 2, balanced = 3, performance = 4 }
local WORDS = { dlss = { 'dlss', MODES }, ['dlss vr'] = { 'vr_dlss', MODES }, upscaler = { 'upscaler', { auto = 0, dlss = 1, fsr = 2 } }, ['framegen by'] = { 'framegen_by', { auto = 0, dlss = 1, fsr = 2 } }, framegen = { 'framegen', { off = 0, ['2x'] = 1, ['3x'] = 2, ['4x'] = 3 } },
    ['dlss traced'] = { 'traced_dlss', { same = 0, dlaa = 1, quality = 2, balanced = 3, performance = 4 } },
    ['traced preset'] = { 'traced_preset', { default = 0, d = 1, e = 2, f = 3 } },
    ['traced view'] = { 'traced_view', { off = 0, direct = 1, bounced = 2, least = 3, meters = 4, albedo = 5, normal = 6 } },
    ['sun rock'] = { 'sun_rock', { round = 0, flat = 1 } },
    preset = { 'preset', { low = 1, medium = 2, high = 3, ultra = 4, off = 5 } },
    view = { 'view', { off = 0, motion = 1, error = 2, depth = 3, kind = 4, sun = 5, sunonly = 6, nosun = 7, bounce = 8, meters = 9,
        rays = 10, closed = 11, truth = 12, between = 13 } } }
local STARTS = setmetatable({}, { __mode = 'k' })   -- each stand-in renderer's start values (for "defaults", default_<key>)
local function model_take(m, line)
    if line == 'defaults' then for k, v in pairs(STARTS[m] or {}) do m[k] = v end return 1 end
    if line == 'helper on' then m.state_helper = 'starting'; return 1 end
    local headset = line:match('^headset (.+)$')   -- the headset's own settings, passed to XIris VR's (refused without them)
    if headset then
        if m.headset_ready ~= '1' then return 0 end
        local s, v = headset:match('^(%S+) (%S+)$')
        if s then m['headset_' .. s] = v elseif headset ~= 'save' and headset ~= 'recenter' and headset ~= 'restart' then return 0 end
        return 1
    end
    if line == 'on' or line == 'off' then m.look = line == 'on' and '1' or '0'; return 1 end
    local name, word = line:match('^(.-) (%S+)$')
    if not name then return 0 end
    if FLAGS[name] and (word == 'on' or word == 'off') then m[FLAGS[name]] = word == 'on' and '1' or '0'; return 1 end
    local n, v = NUMBERS[name], tonumber(word)
    if n and v and v >= n[2] and v <= n[3] then m[n[1]] = n[4] and ('%d'):format(math.floor(v + 0.5)) or ('%.3f'):format(v); return 1 end
    local w = WORDS[name]
    if w and w[2][word] then m[w[1]] = tostring(w[2][word]); return 1 end
    if name == 'cutscene' then   -- cutscenes faster: off or 2 to 6
        local v = word == 'off' and 1 or tonumber(word)
        if v and v >= 1 and v <= 6 and v == math.floor(v) then m.cutscene_speed = tostring(v); return 1 end
    end
    if name == 'fps' or name == 'fps background' then   -- the limit: off, screen or 20 to 1000; behind other windows: off or 5 to 1000
        local lowest, p = name == 'fps' and 20 or 5, word == 'off' and 0 or (name == 'fps' and word == 'screen') and 1 or tonumber(word)
        if p and (p <= 1 or p >= lowest and p <= 1000 and p == math.floor(p)) then
            m[name == 'fps' and 'fps_limit' or 'fps_background'] = tostring(p); return 1
        end
    end
    if name == 'world' then
        local p = word == 'game' and 0 or word == 'screen' and 100 or word:match('^%d+$') and tonumber(word)
        if p and (word == 'game' or p >= 25 and p <= 200) then m.world = tostring(p); return 1 end
    end
    return 0
end
-- One view at a time (look_settings.cpp): a view, a Path Tracing View or AO Only sets the others back.
local function model_send(m, line)
    if model_take(m, line) ~= 1 then return 0 end
    if line:find('^view ') then m.traced_view, m.ao_view = '0', '0'
    elseif line:find('^traced view ') and line ~= 'traced view off' then m.view, m.ao_view = '0', '0'
    elseif line == 'ao view on' then m.view, m.traced_view = '0', '0' end
    return 1
end

-- One look at the game's own look-command-<game>.txt (look-command.txt for a renderer that gives no id) in its folder
-- (Windower's for a renderer that gives none), as the renderer's 250 ms poll: claim, apply, the values, then the answer.
local function renderer(m, sent, game, dir)
    local cmd = (dir or WINDOWER) .. (game and 'look-command-' .. game .. '.txt' or 'look-command.txt')
    if not m or not exists(cmd) then return end
    local line = read(cmd):gsub('[\r\n]+$', '')
    os.remove(cmd)
    if line ~= 'values' then sent[#sent + 1] = line end
    local ok = line == 'values' or model_send(m, line) == 1
    local s = 'format=1\n'
    for k, v in pairs(m) do s = s .. k .. '=' .. v .. '\n' end
    for k, v in pairs(STARTS[m] or {}) do if m[k] ~= v then s = s .. 'default_' .. k .. '=' .. v .. '\n' end end
    local f = io.open(cmd .. '.values', 'w'); f:write(s); f:close()
    f = io.open(cmd .. '.result', 'w'); f:write(ok and 'ok\n' or 'rejected\n'); f:close()
end

-- A fresh copy of the add-on on the stand-in renderer `m` (nil: a game without XIris), in the game `game` (the renderer's
-- XIRIS_GAME; false: none), the renderer's folder `dir` (XIRIS_DIR; false: none, a renderer from 1.0.7 or before) with `name`
-- logged in (false: nobody yet; h.name can change later).
local chat = {}
local function start(m, name, game, dir)
    local h = { m = m, sent = {}, cb = {}, t = 100 }
    if name == nil then h.name = 'Zulu' elseif name then h.name = name end
    if game == nil then h.game = '1111' elseif game then h.game = game end
    if dir == nil then h.dir = RENDERER elseif dir then h.dir = dir end
    if m and not STARTS[m] then local s = {} for k, v in pairs(m) do s[k] = v end STARTS[m] = s end
    -- The panel's box first, then the frame rate's.
    local function new_box()
        local box = { content = '', shown = false, x = 0, y = 0 }
        function box:text(s) if s == nil then return self.content end self.content = s end
        function box:show() self.shown = true end
        function box:hide() self.shown = false end
        function box:visible() return self.shown end
        function box:pos(x, y) if x == nil then return self.x, self.y end self.x, self.y = x, y end
        function box:extents() local n = select(2, self.content:gsub('\n', '')) + 1; return 400, n * 16 end
        function box:hover(x, y) local w, ht = self:extents(); return self.shown and x >= self.x and x <= self.x + w and y >= self.y and y <= self.y + ht end
        function box:destroy() self.destroyed = true end
        return box
    end
    local fake_texts = { new = function(_, settings)
        local box = new_box()
        box.x, box.y = settings.pos.x, settings.pos.y
        if not h.box then h.box = box elseif not h.fps then h.fps = box else h.notice = box end
        return box
    end }
    local env = setmetatable({
        _addon = {},
        windower = {
            addon_path = tmp .. '\\addon\\', windower_path = WINDOWER,
            register_event = function(event, fn) h.cb[event] = fn end,
            dir_exists = function(d) return exists(d .. '\\.') or os.rename(d, d) ~= nil end,
            create_dir = function(d) os.execute('mkdir "' .. d .. '" >nul 2>nul') end,
            add_to_chat = function(_, s) chat[#chat + 1] = s end,
            get_windower_settings = function() return { x_res = 2560, y_res = 1440, ui_x_res = 2560, ui_y_res = 1440 } end,
            ffxi = { get_player = function() return h.name and { name = h.name } or nil end },
            get_dir = function(d)
                local list, p = {}, io.popen('dir /b "' .. d .. '" 2>nul')
                for l in p:lines() do list[#list + 1] = l end
                p:close()
                return list
            end,
        },
        -- (Windower finds a file in the add-on's own folder by its name)
        require = function(name)
            if name == 'texts' then return fake_texts end
            if name == 'xiris_rows' then return dofile(ROWS) end
            return require(name)
        end,
        os = setmetatable({ clock = function() return h.t end,
            getenv = function(k) if k == 'XIRIS_GAME' then return h.game elseif k == 'XIRIS_DIR' then return h.dir end return os.getenv(k) end }, { __index = os }),
    }, { __index = _G })
    local chunk = assert(loadfile(root .. '/addons/windower/xiris/xiris.lua'))
    setfenv(chunk, env)
    chunk()
    h.cb.load()
    return h
end
-- Frames of 60 ms; the renderer looks at its file every frame here.
local function frames(h, n) for _ = 1, n or 1 do h.t = h.t + 0.06; h.cb.prerender(); renderer(h.m, h.sent, h.game, h.dir) end end
local function lines(h) local l = {} for s in (h.box.content .. '\n'):gmatch('(.-)\n') do l[#l + 1] = s end return l end
local function plain(s) return (s:gsub('\\cs%([%d, ]+%)', ''):gsub('\\cr', '')) end
local function shown(h, text) return h.box.shown and plain(h.box.content):find(text, 1, true) ~= nil end
-- The line of the row with this label, else the first line holding the text.
local function row(h, text)
    for i, l in ipairs(lines(h)) do
        local p = plain(l):gsub('^%s+', '')
        if p == text or p:sub(1, #text + 1) == text .. ':' then return i end
    end
    for i, l in ipairs(lines(h)) do if plain(l):find(text, 1, true) then return i end end
end
-- The mouse over a row: 0 move, 1 left button, 2 its release, 4 right button, 10 the wheel.
local function mouse(h, type, text, delta, dx)
    local i = assert(row(h, text), 'no row ' .. text)
    return h.cb.mouse(type, h.box.x + (dx or 20), h.box.y + (i - 1) * 16 + 8, delta or 0, false)
end
local function click(h, text, type, delta) local r = mouse(h, type or 1, text, delta); frames(h, 10); return r end
local function value(h, text) local i = row(h, text); return i and plain(lines(h)[i]):match(':  (.-)%s*$') end
local function grey(h, text) local i = row(h, text); return i and lines(h)[i]:find('\\cs(110, 110, 110)', 1, true) ~= nil end
local function command(h, word) h.cb['addon command'](word) end
local function copy(t) local c = {}; for k, v in pairs(t) do c[k] = v end return c end

-- 1. Nothing saved: nothing is sent at start; //xiris opens the panel on its first tab with the renderer's values.
local m = copy(START)
local h = start(m)
frames(h, 30)
check(#h.sent == 0 and not exists(RENDERER .. 'look-command-1111.txt') and not exists(RENDERER .. 'look-command.txt'), 'nothing saved: nothing at start')
check(not h.box.shown, 'the panel starts closed')
command(h)
frames(h, 10)
check(value(h, 'Tab') == '< Display >  (1 of 11)' and shown(h, 'V-Sync'), '//xiris opens the panel on the first tab')
check(value(h, 'V-Sync') == 'Off' and value(h, 'Sharpening') == '< 30% >'
    and value(h, 'Render Scale') == '< 100% (Window) >', 'the renderer\'s values are shown')
check(not shown(h, 'Lens Edge Optimization') and not shown(h, 'headset'), 'in flat: nothing of the headset')
-- 2. The tab row: a click the next tab, a right-click or the wheel down the one before, round the ends; //xiris <tab>.
click(h, 'Tab')
check(value(h, 'Tab') == '< Upscaling >  (2 of 11)' and shown(h, 'NVIDIA DLSS / DLAA'), 'the tab row: a click, the next tab')
click(h, 'Tab', 4)
check(value(h, 'Tab') == '< Display >  (1 of 11)', 'a right-click, the tab before')
click(h, 'Tab', 10, -120)
check(value(h, 'Tab') == '< VR >  (11 of 11)' and shown(h, 'Lens Edge Optimization'), 'the wheel down, round the ends')
check(grey(h, 'Lens Edge Optimization') and grey(h, 'Recenter View') and shown(h, 'VR only'), 'in flat: the VR tab greyed')
local n_vr = #h.sent
click(h, 'Lens Edge Optimization'); click(h, 'Recenter View')
check(#h.sent == n_vr, 'and it sends nothing')
click(h, 'Tab')
check(value(h, 'Tab') == '< Display >  (1 of 11)', 'and round again')
for i, t in ipairs(R.TABS) do
    command(h, t[1]); frames(h)
    check(h.box.shown and value(h, 'Tab') == ('< %s >  (%d of %d)'):format(t[2], i, #R.TABS), '//xiris ' .. t[1] .. ' opens on its tab')
    check(not shown(h, 'Eye adaptation'), 'eye adaptation is gone (' .. t[1] .. ')')
end
command(h, 'diagnostics'); frames(h)
check(value(h, 'Tab') == '< Diagnostics >  (10 of 11)', 'a new tab word: //xiris diagnostics')
command(h, 'SUN'); frames(h)
check(value(h, 'Tab') == '< Sun & Moon >  (3 of 11)', 'a tab\'s word in capitals too')
command(h)
check(not h.box.shown, '//xiris alone closes it')
command(h)
check(h.box.shown and value(h, 'Tab') == '< Sun & Moon >  (3 of 11)', 'and opens it again on the same tab')
command(h, 'display'); frames(h, 10)
-- 3. A toggle: sent, shown, saved; the click is kept from the game, a mouse outside the panel is not.
check(click(h, 'V-Sync') == true, 'a click on the panel is kept from the game')
check(h.sent[#h.sent] == 'vsync on' and value(h, 'V-Sync') == 'On' and saved():find('vsync=1', 1, true), 'a toggle: sent, shown, saved')
check(h.cb.mouse(1, h.box.x + 1000, h.box.y, 0, false) == nil and h.cb.mouse(2, h.box.x + 1000, h.box.y, 0, false) == nil, 'a click elsewhere goes to the game')
check(mouse(h, 2, 'V-Sync') == true, 'its release too')
-- 4. A slider: a step each way, the wheel both ways, clamped at the end; quick clicks shown at once, sent one at a time.
click(h, 'Sharpening')
check(h.sent[#h.sent] == 'sharpen 0.350' and value(h, 'Sharpening') == '< 35% >' and saved():find('sharpen=0.350', 1, true), 'a slider: a step more, sent and saved')
click(h, 'Sharpening', 10, -120); click(h, 'Sharpening', 4)
check(h.sent[#h.sent] == 'sharpen 0.250' and value(h, 'Sharpening') == '< 25% >', 'the wheel down and a right-click: a step less each')
click(h, 'Sharpening', 10, 120)
check(h.sent[#h.sent] == 'sharpen 0.300', 'the wheel up: a step more')
for _ = 1, 30 do mouse(h, 1, 'Sharpening') end
check(value(h, 'Sharpening') == '< 100% >', 'clicks are shown at once, up to the end')
local n = #h.sent
frames(h, 20)
check(#h.sent <= n + 2 and h.sent[#h.sent] == 'sharpen 1.000' and m.sharpen == '1.000', 'one command at a time, the newest kept')
-- 5. A choice: the next item, a right-click the one before.
click(h, 'Render Scale')
check(h.sent[#h.sent] == 'world 125' and value(h, 'Render Scale') == '< 125% >' and saved():find('world=125', 1, true), 'a choice: the next item, sent and saved')
click(h, 'Render Scale', 4)
check(h.sent[#h.sent] == 'world screen' and m.world == '100' and saved():find('world=100', 1, true), 'a right-click: the item before')
-- 6. DLSS's modes: a click the next, a right-click the one before, round the ends; the mode in use never sent again.
local DLSS = 'NVIDIA DLSS / DLAA'
command(h, 'dlss'); frames(h)
check(value(h, DLSS) == '< DLAA >', 'the mode in use is shown')
click(h, DLSS)
check(h.sent[#h.sent] == 'dlss quality' and value(h, DLSS) == '< Quality >' and saved():find('dlss=2', 1, true), 'DLSS: the next mode, sent and saved')
click(h, DLSS, 4); click(h, DLSS, 4)
check(h.sent[#h.sent] == 'dlss off' and value(h, DLSS) == '< Off >', 'a right-click: the mode before')
local before = #h.sent
click(h, DLSS, 4)
check(#h.sent == before + 1 and h.sent[#h.sent] == 'dlss performance', 'round the ends (never the mode in use again)')
click(h, DLSS)
check(h.sent[#h.sent] == 'dlss off' and saved():find('dlss=0', 1, true), 'and round again')
-- 7. The checks: sent, never saved; the view row sends its word.
command(h, 'checks'); frames(h)
local file = saved()
click(h, 'Show Light Sources')
check(h.sent[#h.sent] == 'lamps balls on' and m.lamps_balls == '1' and value(h, 'Show Light Sources') == 'On', 'a check: sent')
check(saved() == file, 'a check: never saved')
for _ = 1, 5 do click(h, 'Lighting View') end
check(h.sent[#h.sent] == 'view meters' and m.view == '9' and value(h, 'Lighting View') == '< GI Light Probes >', 'the view row: "view meters"')
check(saved() == file, 'the view row saves nothing')
frames(h, 10)
check(shown(h, 'GI Light Probes: each probe as a dot'), 'the chosen view\'s colors said under it')
for _ = 1, 5 do click(h, 'Lighting View', 4) end
check(h.sent[#h.sent] == 'view off' and value(h, 'Lighting View') == '< Normal >', 'back to the picture')
click(h, 'Lighting View', 4)
check(h.sent[#h.sent] == 'view between' and value(h, 'Lighting View') == '< Generated Frames Only >', 'round the end: the last view')
click(h, 'Lighting View')
check(h.sent[#h.sent] == 'view off', 'and back')
m.check_on, m.check_off = 'Ray-Traced Sun & Moon Shadows', ''
frames(h, 30)
check(shown(h, 'Turned on while it shows: Ray-Traced Sun & Moon Shadows.') and not shown(h, 'Turned off while it shows'),
    'what a check holds is said')
m.check_on = ''
-- 8. Greyed rows send nothing; under path tracing the rows it does its own way are greyed or noted, and why.
command(h, 'traced'); frames(h)
check(grey(h, 'Surface Roughness') and not grey(h, 'Path Tracing'), 'its roughness greyed while path tracing is off')
before = #h.sent
click(h, 'Surface Roughness'); click(h, 'Surface Roughness', 4); click(h, 'Surface Roughness', 10, -120)
check(#h.sent == before, 'a greyed row sends nothing')
command(h, 'shade'); frames(h)
check(not grey(h, 'Character AO') and not shown(h, 'Path Tracing shades corners itself'), 'without path tracing: AO and on characters, no note')
m.state_traced = 'on'
frames(h, 30)
check(grey(h, 'Character AO') and shown(h, 'Path Tracing shades them itself'), 'under path tracing: contact shading on characters greyed, and why')
check(grey(h, 'Ambient Occlusion (AO)') and shown(h, 'Path Tracing shades corners itself'), 'and AO itself, and why')
click(h, 'Character AO')
check(#h.sent == before, 'and it sends nothing')
command(h, 'bounce'); frames(h)
local i = row(h, 'Color Bleeding')
check(not grey(h, 'Color Bleeding') and plain(lines(h)[i + 1]):find('Partly: the light probes', 1, true),
    'a row that acts in part: its note under it')
m.state_traced = nil
frames(h, 30)
check(not shown(h, 'Partly: the light probes'), 'the note gone with path tracing')
command(h, 'shade'); frames(h)
-- 9. A button: what it sets is sent and saved, its checks sent only.
click(h, 'Reset Shadow Darkness (0%, 0%)')
check(h.sent[#h.sent - 1] == 'sun darkness 0.000' and h.sent[#h.sent] == 'sun characters shade 0.000'
    and value(h, 'Shadow Darkness') == '< +0% >', 'a button: its commands sent')
check(saved():find('sun_darkness=0.000\n', 1, true) and saved():find('sun_characters_shade=0.000\n', 1, true), 'its settings saved')
command(h, 'checks'); m.sun_tuning, m.sun_run = '0', '1'
frames(h, 30)
before = #h.sent
click(h, 'Turn All Diagnostics Off')
local sent_off = {}
for k = before + 1, #h.sent do sent_off[#sent_off + 1] = h.sent[k] end
check(#sent_off == 4 and has(sent_off, 'view off') and has(sent_off, 'lamps balls off') and has(sent_off, 'sun tuning on') and has(sent_off, 'sun run off')
    and m.sun_tuning == '1' and m.lamps_balls == '0' and m.sun_run == '0', 'the diagnostics off: sent')
check(not saved():find('sun_tuning', 1, true), 'its checks not saved')
command(h, 'shade'); frames(h)
-- 10. Every row's help shows whole under the mouse, and every row's commands are ones the renderer takes.
for _, t in ipairs(R.TABS) do
    command(h, t[1]); frames(h)
    for _, r in ipairs(R.rows(t[1], m)) do
        if r.help then
            mouse(h, 0, r.label)
            local l, help = lines(h), {}
            for k = #l - 6, #l - 1 do help[#help + 1] = plain(l[k]) end
            local text = table.concat(help, ' '):gsub('%s+', ' '):gsub('^ ', ''):gsub(' $', '')
            check(text == r.help:gsub('%s+', ' '), 'the whole help of ' .. r.label)
        end
    end
end
h.cb.mouse(0, h.box.x + 1000, h.box.y, 0, false)
for _, vr in ipairs({ '0', '1' }) do
    local v = copy(START)
    v.state_vr = vr
    for _, t in ipairs(R.TABS) do
        for _, r in ipairs(R.rows(t[1], v)) do
            local send, list = R.COMMANDS[r.key], {}
            check(not r.key or r.kind == 'view' or send or (R.LOCAL[r.key] and R.REMEMBER[r.key]) or R.HEADSET[r.key], 'a command for ' .. tostring(r.key))
            if R.HEADSET[r.key] then   -- (the headset's own: the renderer's VR channel, never the look's)
                check(r.headset and not R.REMEMBER[r.key] and R.headset_line(r.key, r.lo and r.lo / r.scale or 1):match('^[%l_]+ %-?[%d.]+$'),
                    'the headset\'s ' .. r.key .. ': a VR line, not saved by the panel')
            elseif R.LOCAL[r.key] then list = {}   -- (the panel's own: never sent)
            elseif r.kind == 'toggle' then list = { send('0'), send('1') }
            elseif r.kind == 'slider' then list = { send(r.lo / r.scale), send(r.hi / r.scale) }
            elseif r.kind == 'modes' then for k = 0, 4 do list[#list + 1] = send(k) end
            elseif r.kind == 'choice' then for _, it in ipairs(r.items) do list[#list + 1] = send(it[1]) end
            elseif r.kind == 'view' then for _, it in ipairs(r.items) do list[#list + 1] = 'view ' .. it[3] end end
            for _, line in ipairs(list) do check(model_send(copy(START), line) == 1, 'the renderer takes "' .. line .. '"') end
            if send then check((R.REMEMBER[r.key] == true) ~= (r.check == true), r.key .. ': remembered unless a check') end
        end
    end
end
-- 11. Help for the row under the mouse; the title moves the panel, and its place is saved.
command(h, 'shade'); frames(h)
mouse(h, 0, 'Ambient Occlusion (AO)'); frames(h)
check(shown(h, 'Spots with little open space'), 'the help of the row under the mouse')
local x0, y0 = h.box.x, h.box.y
check(mouse(h, 1, 'XIris') == true, 'the title is taken')
h.cb.mouse(0, x0 + 20 + 50, y0 + 8 + 30, 0, false)
h.cb.mouse(2, x0 + 20 + 50, y0 + 8 + 30, 0, false)
check(h.box.x == x0 + 50 and h.box.y == y0 + 30 and saved():find('x=' .. (x0 + 50), 1, true), 'dragged by its title, the place saved')
-- 12. What the renderer finds out by itself is shown (read again every second while open): a stopped helper, and its button.
m.state_helper = 'stopped'
frames(h, 30)
check(shown(h, 'have stopped') and row(h, 'Restart Lighting & Upscaling') < row(h, 'Tab'), 'a stopped helper is shown at the top')
click(h, 'Restart Lighting & Upscaling')
check(h.sent[#h.sent] == 'helper on', 'the button asks for the helper at once')
-- Its file missing: where it belongs, and the button (a copied file starts). Another version's: what to do, no button.
m.state_helper, m.state_helper_why = 'stopped', 'missing'
frames(h, 30)
check(shown(h, 'xiris-helper.exe is not in the xiris folder') and row(h, 'Restart Lighting & Upscaling'), 'a missing helper: said where it belongs, and the button')
m.state_helper, m.state_helper_why = 'stopped', 'other version'
frames(h, 30)
check(shown(h, 'from different XIris') and not shown(h, 'restart by themselves') and not row(h, 'Restart Lighting & Upscaling'),
    'another version\'s helper: said, and no button')
m.state_helper, m.state_helper_why = 'starting', ''
-- 13. What this machine cannot do, each with its reason. In VR the headset's rows.
m.state_dlss_available, m.state_dlss_why = 'no', 'not an NVIDIA graphics card'
m.state_rt, m.state_rt_why = 'no', 'this graphics card or its driver cannot ray trace'
command(h, 'sun'); frames(h, 30)
check(shown(h, 'Ray tracing is unavailable: this graphics card') and shown(h, 'cannot ray trace') and grey(h, 'Ray-Traced Sun & Moon Shadows'), 'no ray tracing: said, the lighting greyed')
before = #h.sent
click(h, 'Ray-Traced Sun & Moon Shadows')
check(#h.sent == before and m.sun == '1', 'and it sends nothing')
command(h, 'dlss'); frames(h)
check(shown(h, 'DLSS is unavailable: not an NVIDIA graphics card.'), 'no DLSS: said')
m.state_upscaler, m.dlss = 'fsr', '1'
frames(h, 30)
check(value(h, 'AMD FSR / Native AA') == '< Native AA >' and not shown(h, 'NVIDIA DLSS / DLAA'), 'FSR in use: its name and Native AA')
check(value(h, 'Frame Generator') == '< Automatic (NVIDIA where it runs, else AMD) >', 'the frame generator: automatic at start')
click(h, 'Frame Generator')
check(h.sent[#h.sent] == 'framegen by dlss' and saved():find('framegen_by=1', 1, true), 'the frame generator: the next one, sent and saved')
click(h, 'Frame Generator', 4)
check(h.sent[#h.sent] == 'framegen by auto', 'and back')
m.state_upscaler, m.dlss = 'dlss', '0'
frames(h, 30)
m.state_dlss_available, m.state_rt, m.state_vr = 'yes', 'yes', '1'
frames(h, 30)
check(grey(h, 'NVIDIA DLSS / DLAA') and shown(h, 'In VR: VR DLSS, on the VR tab'), 'in VR: flat\'s DLSS greyed, and why')
command(h, 'vr'); frames(h)
check(value(h, 'VR DLSS / DLAA') == '< Balanced >' and not grey(h, 'VR DLSS / DLAA'), 'in VR: the headset\'s mode')
click(h, 'Lens Edge Optimization')
check(h.sent[#h.sent] == 'vr edge 40.000' and saved():find('vr_edge=40.000', 1, true), 'in VR: the lens edge')
check(grey(h, 'Recenter View') and grey(h, 'Menu Distance'), 'in VR: the headset\'s own settings wait for the renderer\'s')
m.headset_ready, m.headset_ui_dist, m.headset_level = '1', '1.5', '0'
frames(h, 30)
check(not grey(h, 'Menu Distance') and value(h, 'Menu Distance') == '< 1.50 m >', 'with XIris VR\'s settings: the headset\'s rows, its values')
click(h, 'Menu Distance'); frames(h, 10)
check(h.sent[#h.sent - 1] == 'headset ui_dist 1.75' and h.sent[#h.sent] == 'headset save' and m.headset_ui_dist == '1.75',
    'a headset slider: through the command file, then saved by the renderer')
click(h, 'Keep Horizon Level'); frames(h, 10)
check(h.sent[#h.sent - 1] == 'headset level 1' and h.sent[#h.sent] == 'headset save', 'a headset switch')
click(h, 'Recenter View'); frames(h, 10)
check(h.sent[#h.sent] == 'headset recenter', 'Recenter View')
check(not saved():find('headset', 1, true), 'the panel\'s file keeps none of them')
command(h, 'display'); frames(h)
check(grey(h, 'V-Sync') and shown(h, 'In VR: the headset sets the pace') and not grey(h, 'Sharpening'),
    'in VR: vertical sync greyed with why, sharpening works')
m.state_vr = '0'
-- 13a. The quality preset: Medium at start; a click the next, sent and remembered, and the panel's own saved copies of what a
-- preset sets forgotten (the next start: the preset, then what is changed after it); Custom once one of them changes.
command(h, 'display'); frames(h, 30)
check(value(h, 'Quality Preset') == '< Medium >', 'the preset in use')
click(h, 'Maximum Level of Detail (LOD)')
check(saved():find('\ndetail=0\n', 1, true) ~= nil, 'a setting a preset sets, changed and saved')
click(h, 'Quality Preset')
check(h.sent[#h.sent] == 'preset high' and value(h, 'Quality Preset') == '< High >' and saved():find('preset=3\n', 1, true)
    and not saved():find('\ndetail=', 1, true), 'a preset: sent, remembered, the saved detail forgotten')
m.preset = '0'; frames(h, 30)
check(value(h, 'Quality Preset') == '< Custom >', 'Custom when the settings match no preset')
-- 13b. Show frame rate (//xiris fps, or its row): kept by the panel and never sent, remembered; a box with the rate.
before = #h.sent
command(h, 'fps'); frames(h, 20)
check(h.fps.shown and plain(h.fps.content) == 'FPS 17' and saved():find('show_fps=1', 1, true) and #h.sent == before,
    '//xiris fps: the rate shown (frames of 60 ms), remembered, nothing sent')
m.state_shown, m.state_shown_fps = 'fg', '140'; frames(h, 40)
check(h.fps.content:find('FPS 17\nFG 140', 1, true) and #h.sent == before, 'with frame generation: the frames shown under the game\'s (FG)')
m.state_shown, m.state_shown_fps = 'sw', '90'; frames(h, 40)
check(h.fps.content:find('FPS 17\nSW 90', 1, true) and #h.sent == before, 'with spacewarp: the headset\'s pictures (SW)')
m.state_shown, m.state_shown_fps = '', '0'
command(h, 'display'); frames(h, 20)
check(value(h, 'FPS Counter') == 'On', 'its row says so')
click(h, 'FPS Counter')
check(not h.fps.shown and saved():find('show_fps=0', 1, true) and #h.sent == before, 'its row switches it off; nothing sent')
-- 14. The next start: what was saved is sent once the renderer is ready, in the shared order, without opening the panel;
-- a check or eye adaptation in the file is not.
h.cb['addon command'](); frames(h); h.cb.unload()
check(not h.box.shown and h.box.destroyed and h.fps.destroyed, 'closed and gone at unload')
local f = io.open(char_file(), 'a'); f:write('eyes=1\nlamps_balls=1\n'); f:close()
local m2 = copy(START)
m2.ready = '0'
local h2 = start(m2)
frames(h2, 40)
check(#h2.sent == 0, 'nothing sent before the renderer is ready')
m2.ready = '1'
frames(h2, 200)
-- (the preset first; the lens edge saved before it went with it: a preset sets it)
check(table.concat(h2.sent, ', ') == 'preset high, world screen, vsync on, sharpen 1.000, sun darkness 0.000, sun characters shade 0.000, dlss off, framegen by auto',
    'the saved settings sent at the next start, in order: ' .. table.concat(h2.sent, ', '))
check(m2.vsync == '1' and m2.dlss == '0' and m2.sharpen == '1.000' and m2.preset == '3' and m2.eyes == '0' and m2.lamps_balls == nil,
    'the renderer has them, and no check or eye adaptation')
local count = #h2.sent
frames(h2, 200)
check(#h2.sent == count, 'and only once')
check(h2.box.x == x0 + 50 and h2.box.y == y0 + 30, 'the panel opens where it was left')
-- 14b. A place saved in a wider window (flat at 5120 wide, then the headset's 2560 x 1440) stays on the screen.
do
    local file = saved()
    local f = io.open(char_file(), 'w'); f:write('x=3530\ny=1834\n'); f:close()
    local hw = start(copy(START))
    check(hw.box.x == 2560 - 480 and hw.box.y == 1440 - 240, 'a place off the screen is brought onto it: ' .. hw.box.x .. ',' .. hw.box.y)
    hw.cb.unload()
    f = io.open(char_file(), 'w'); f:write(file); f:close()
end
-- 15. A middle-click puts one setting back to its start value (default_<key>) and forgets it. Reset to Defaults takes a
-- second click (never the right button or the wheel), then puts every setting back ("defaults"); nothing is sent at the
-- next start; the panel's place is kept.
command(h2, 'display'); frames(h2, 10)
check(value(h2, 'V-Sync') == 'On' and saved():find('vsync=1', 1, true), 'V-Sync on, and saved')
click(h2, 'V-Sync', 7)
check(h2.sent[#h2.sent] == 'vsync off' and m2.vsync == '0' and value(h2, 'V-Sync') == 'Off' and not saved():find('vsync', 1, true),
    'a middle-click: back to its start value, no longer saved')
local n2 = #h2.sent
click(h2, 'V-Sync', 7)
check(#h2.sent == n2, 'at its start value: a middle-click sends nothing')
check(shown(h2, 'Middle-click: default.'), 'the panel says so')
click(h2, 'Reset to Defaults', 4); click(h2, 'Reset to Defaults', 10, -1); click(h2, 'Reset to Defaults', 10, 1)
check(#h2.sent == n2 and shown(h2, 'Reset to Defaults') and not shown(h2, 'click again'), 'the right button and the wheel do nothing there')
click(h2, 'Reset to Defaults')
check(#h2.sent == n2 and shown(h2, 'Reset to Defaults: click again to reset everything'), 'a first click asks for a second')
click(h2, 'Reset to Defaults')
check(h2.sent[#h2.sent] == 'defaults' and m2.sharpen == START.sharpen and m2.preset == START.preset, 'the second: every setting back')
check(saved() == ('x=%d\ny=%d\n'):format(x0 + 50, y0 + 30), 'nothing saved, but for the panel\'s place: ' .. saved())
h2.cb.unload()
local m3 = copy(START)
local h3 = start(m3)
frames(h3, 40)
check(#h3.sent == 0 and h3.box.x == x0 + 50, 'nothing sent at the next start, the panel where it was')
-- 16. A game without XIris: said in the panel.
h3.cb.unload()
os.remove(char_file())
local h4 = start(nil)
h4.cb['addon command']()
frames(h4, 40)
check(shown(h4, 'XIris is not running in this game.'), 'without XIris: said in the panel')
-- 17. Several games started from one folder (multiboxing), four here: each panel talks to its own game
-- (look-command-<game>.txt) and saves for its own character; a change in one reaches no other. A character with no file of
-- their own starts from the old shared settings.txt (its place for the panel too).
local names = { 'Alpha', 'Bravo', 'Charlie', 'Delta' }
do
    local f = io.open(tmp .. '\\addon\\data\\settings.txt', 'w'); f:write('sharpen=0.500\nx=300\ny=310\n'); f:close()
    local games = {}
    for i, name in ipairs(names) do local g = copy(START); games[i] = { m = g, h = start(g, name, tostring(2000 + i)) } end
    local function all(n) for _ = 1, n do for _, g in ipairs(games) do frames(g.h) end end end
    all(60)
    for _, g in ipairs(games) do
        check(g.m.sharpen == '0.500' and saved(g.h.name):find('sharpen=0.500', 1, true) and g.h.box.x == 300 and g.h.box.y == 310,
            g.h.name .. ': the old shared settings at the first login')
    end
    local b = games[2].h
    command(b, 'display'); frames(b, 10)
    click(b, 'V-Sync'); all(20)
    check(games[2].m.vsync == '1' and saved('Bravo'):find('vsync=1', 1, true), 'Bravo\'s change: Bravo\'s game and file')
    for _, i in ipairs({ 1, 3, 4 }) do
        check(games[i].m.vsync == '0' and not saved(names[i]):find('vsync', 1, true), names[i] .. ': untouched by Bravo\'s change')
    end
    command(games[1].h, 'display'); all(30)
    check(value(games[1].h, 'V-Sync') == 'Off' and value(b, 'V-Sync') == 'On', 'each panel shows its own game\'s values')
    for _, g in ipairs(games) do g.h.cb.unload() end
    -- The next start of all four: each game gets its own character's settings.
    for i, name in ipairs(names) do
        f = io.open(char_file(name), 'w'); f:write(('sharpen=%.3f\n'):format(i / 10)); f:close()
    end
    for i, name in ipairs(names) do local g = copy(START); games[i] = { m = g, h = start(g, name, tostring(3000 + i)) } end
    all(200)
    for i, g in ipairs(games) do
        check(g.m.sharpen == ('%.3f'):format(i / 10) and #g.h.sent == 1, names[i] .. ': their own settings at the next start')
        g.h.cb.unload()
    end
end
-- 18. Nobody logged in yet: changes apply, are not saved, and the panel says so; at login the character's settings are
-- sent; at a switch to another character every setting goes back to its start value first, then theirs.
do
    local f = io.open(char_file('Echo'), 'w'); f:write('sharpen=0.700\n'); f:close()
    f = io.open(char_file('Foxtrot'), 'w'); f:write('dlss=3\n'); f:close()
    local mm = copy(START)
    local hh = start(mm, false, '4001')
    command(hh, 'display'); frames(hh, 20)
    check(shown(hh, 'Changes apply at once; log in to save them.') and not shown(hh, 'Copy From'), 'before login: said, nothing to copy')
    click(hh, 'V-Sync')
    check(mm.vsync == '1' and not saved('Echo'):find('vsync', 1, true), 'before login: applied, not saved')
    hh.name = 'Echo'; frames(hh, 60)
    check(mm.sharpen == '0.700' and shown(hh, 'Settings for Echo.') and not has(hh.sent, 'defaults'), 'at login: Echo\'s settings')
    hh.name = nil; frames(hh, 30)
    check(mm.sharpen == '0.700', 'logged out: the settings stay')
    hh.name = 'Foxtrot'; frames(hh, 80)
    local at_defaults, at_dlss
    for i, line in ipairs(hh.sent) do
        if line == 'defaults' then at_defaults = i end
        if line == 'dlss balanced' then at_dlss = i end
    end
    check(at_defaults and at_dlss and at_defaults < at_dlss and mm.sharpen == START.sharpen and mm.vsync == '0' and mm.dlss == '3',
        'a switch: the start values, then Foxtrot\'s')
    hh.cb.unload()
end
-- 19. Copy From: the other characters with saved settings, in name order; a second click takes the chosen one's settings,
-- at once and in the file; the panel stays where it is.
do
    local f = io.open(char_file('Golf'), 'w'); f:write('x=111\ny=222\nvsync=1\n'); f:close()
    local mc = copy(START)
    local hc = start(mc, 'Golf', '5001')
    command(hc, 'display'); frames(hc, 60)
    check(mc.vsync == '1' and value(hc, 'Copy From') == '< Alpha >' and shown(hc, 'Settings for Golf.'), 'Copy From: the first other character')
    click(hc, 'Copy From'); click(hc, 'Copy From', 4); click(hc, 'Copy From')
    check(value(hc, 'Copy From') == '< Bravo >', 'a click the next, a right-click the one before')
    click(hc, 'Copy Bravo\'s Settings')
    check(mc.sharpen == START.sharpen and shown(hc, 'Copy: click again to replace Golf\'s settings'), 'a first click asks for a second')
    click(hc, 'Copy: click again to replace Golf\'s settings'); frames(hc, 60)
    check(mc.sharpen == '0.200' and mc.vsync == '0' and has(hc.sent, 'defaults'), 'the second: Bravo\'s settings, from the start values')
    check(saved('Golf') == 'sharpen=0.200\nx=111\ny=222\n', 'and in Golf\'s file, the panel\'s place kept: ' .. saved('Golf'))
    check(saved('Bravo') == 'sharpen=0.200\n', 'Bravo\'s own file as it was')
    hc.cb.unload()
end
-- 20. A renderer that gives no game id (or a Windower whose Lua cannot see it): the shared look-command.txt, as before.
do
    local ms = copy(START)
    local hs = start(ms, 'Hotel', false)
    command(hs, 'display'); frames(hs, 20)
    click(hs, 'V-Sync')
    check(ms.vsync == '1' and hs.sent[#hs.sent] == 'vsync on' and saved('Hotel'):find('vsync=1', 1, true), 'without a game id: look-command.txt')
    hs.cb.unload()
end
-- 21. The files beside d3d8.dll, wherever it is (XIRIS_DIR), never in Windower's folder (KraturLabs/XIris#22); a renderer from
-- 1.0.7 or before gives no folder and serves them in Windower's.
check(exists(RENDERER .. 'look-command-1111.txt.values') and not exists(WINDOWER .. 'look-command-1111.txt.values'), 'beside d3d8.dll, not in Windower' .. "'" .. 's folder')
do
    local mo = copy(START)
    local ho = start(mo, 'India', '6001', false)
    command(ho, 'display'); frames(ho, 20)
    click(ho, 'V-Sync')
    check(mo.vsync == '1' and exists(WINDOWER .. 'look-command-6001.txt.values') and not exists(RENDERER .. 'look-command-6001.txt.values'),
        'a renderer from 1.0.7 or before: Windower' .. "'" .. 's folder')
    ho.cb.unload()
end
-- 22. A zone the game could not load: said on the screen with the panel shut (asked every 5 s), in the panel when open,
-- with a game of 2 GB; a game without XIris is never asked.
do
    local mz = copy(START)
    local hz = start(mz, 'Juliett')
    frames(hz, 5)
    check(not hz.notice.shown, 'no notice while the zone is loaded')
    mz.state_zone_notice = 'The game could not load this zone.'
    mz.state_memory_notice = 'This game has 2 GB of memory to work with.'
    frames(hz, 100)
    check(hz.notice.shown and hz.notice.content == 'The game could not load this zone.' and not hz.box.shown, 'a lost zone: on the screen, panel shut')
    command(hz); frames(hz, 10)
    check(not hz.notice.shown and shown(hz, 'could not load this zone') and shown(hz, '2 GB of memory'), 'the panel open: both in it')
    command(hz); mz.state_zone_notice = ''; frames(hz, 100)
    check(not hz.notice.shown, 'a zone loaded again: gone')
    hz.cb.unload()
    local hn = start(nil, false, false)   -- (nobody logged in: nothing saved to send either)
    frames(hn, 100)
    check(not exists(RENDERER .. 'look-command.txt') and not exists(WINDOWER .. 'look-command.txt'), 'a game without XIris: never asked')
    hn.cb.unload()
end
check(#chat == 0, 'nothing is ever written to the chat')
os.execute('rmdir /s /q "' .. tmp .. '" >nul 2>nul')
print(('Windower settings panel: %d checks passed'):format(tests))
