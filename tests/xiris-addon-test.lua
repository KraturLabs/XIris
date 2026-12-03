-- Offline test of addons/xiris (no game, no Ashita): luajit tests\xiris-addon-test.lua
-- A stand-in renderer (its values and the commands it takes, as src/native/look_settings.cpp; tests/look-settings-test.cpp
-- checks the same command forms against the real one) and a recording ImGui. Checks the tabs, that rows are greyed where
-- they cannot act (what they need is off, or path tracing runs), saving and the next start, the developer add-on's
-- settings coming over once, and that nothing is ever written to the chat.
local ffi = require('ffi');
local root = (arg and arg[0] or ''):match('^(.*)[\\/]tests[\\/]') or '.';
package.path = root .. '/addons/xiris/?.lua;' .. package.path;
local R = require('xiris_rows');
local tests = 0;
local function check(ok, what) tests = tests + 1; if not ok then error('FAIL: ' .. what, 2); end end
local function has(list, item) for _, v in ipairs(list) do if v == item then return true; end end return false; end
local function wait_ms(ms) local t0 = os.clock(); while (os.clock() - t0) * 1000 < ms do end end
local function read_file(path) local f = io.open(path, 'rb'); if not f then return nil; end local s = f:read('*a'); f:close(); return s; end
local function write_file(path, s) local f = assert(io.open(path, 'w')); f:write(s); f:close(); end
local tmp = (os.getenv('TEMP') or '.') .. '\\xiris-test-' .. tostring(os.time()) .. '-' .. tostring(math.random(100000));
os.execute('mkdir "' .. tmp .. '\\config\\addons\\xiris\\characters" >nul 2>nul');
os.execute('mkdir "' .. tmp .. '\\config\\addons\\xirisdev" >nul 2>nul');
-- Saved per character (Zulu's file unless another is named); settings.txt is where the panel saved for everyone before.
local function char_file(name) return tmp .. '\\config\\addons\\xiris\\characters\\' .. (name or 'Zulu') .. '.txt'; end
local settings, shared = char_file(), tmp .. '\\config\\addons\\xiris\\settings.txt';
local dev_options = tmp .. '\\config\\addons\\xirisdev\\options.txt';
local function saved(name) return ((read_file(char_file(name)) or ''):gsub('\r', '')); end
local function saved_has(line) return ('\n' .. saved()):find('\n' .. line .. '\n', 1, true) ~= nil; end
local function saved_num(key) return tonumber(saved():match('%f[%w_]' .. key .. '=([^\n]+)')); end

-- The shared rows file is the same in both panels' folders.
check(read_file(root .. '/addons/xiris/xiris_rows.lua') == read_file(root .. '/addons/windower/xiris/xiris_rows.lua'),
    'the rows file is the same in the Ashita and the Windower folder');

-- The renderer: the start values (look_start, roughly) and what this machine can do.
local START = { ready = '1', look = '1', preset = '2', preset_keys = 'sun,detail,sun_cutouts,sun_soft,sun_bounce,lamps_own,lamps_all,ao,ao_bodies,shafts,traced_bounces,traced_lamps,lamp_size,lamps_far,vr_edge', world = '100', vsync = '0', fps_limit = '1', fps_background = '0', cutscene_speed = '1', framegen = '0', state_timing = 'on', state_smooth = '44 of 44',
    detail = '1', aniso = '1', sharpen = '0.300', dlss = '1', upscaler = '0', vr_dlss = '3', vr_edge = '35.000', dlss_effects = '1', sun = '1', sun_cutouts = '1', plant_self = '1.000', sun_characters = '1',
    bodies_pixel = '1', sun_own = '1', sun_rock = '0', rock_soft = '0.000', sun_layers = '1', sun_layers_drawn = '0', sun_all = '1', sun_soft = '1',
    sun_size = '0.530', sun_horizon = '1', sun_horizon_height = '8.000', sun_tilt = '15.000', night = '0.500', sun_bounce = '1',
    bounce_strength = '1.000', bounce_sky = '1.000', bounce_back = '1.000', bounce_colour = '1.000', bounce_speed = '0.500',
    bounce_lamps = '1', bounce_lamp_strength = '1.000', bounce_ours = '1', bounce_fill = '0.000', min_light = '0.750',
    glow_light = '0.500', bounce_floor = '0.350', bounce_caves = '1', sun_strength = '1.000', sun_darkness = '0.300', sun_characters_shade = '0.200', paint_shade = '1.000', ao = '1',
    ao_strength = '0.600', ao_radius = '1.500', ao_bodies = '1', lamps_own = '1', lamps_place = '1', lamps_add = '1',
    lamps_body = '1', lamps_single = '1', lamps_crystals = '1', lamps_windows = '1', lamps_plants = '0', lamps_all = '1',
    lamps_indoors = '1', lamps_indoor_light = '0.500', lamps_enclosed = '1', lamps_marked = '1', lamp_strength = '1.000', lamp_reach = '1.000', lamp_size = '0.300', lamps_far = '3.000',
    spell_light = '1.000', spell_reach = '7.000', halos = '0.000', traced = '0', traced_dlss = '0', traced_bounces = '1',
    traced_characters = '1.300', traced_lamps = '1', traced_preset = '0', traced_sky = '1.000', traced_dome = '1',
    traced_shine = '0.000', traced_rough = '0.350', traced_surfaces = '1', traced_water = '0.000', traced_screen = '1',
    material_maps = '0.000', shafts = '1', shaft_strength = '0.500', glows = '0', glows_still = '1', lamp_halos = '0', air_fog = '0.000', streaks = '0.000', mist = '0.000', gear_shine = '0',
    traced_view = '0', ao_view = '0', lamps_balls = '0', material_check = '0', sun_tuning = '1', scenery_paint = '1', characters_ambient = '1',
    sun_stage = '0', sun_hour = '12.000', sun_run = '0', sun_day_minutes = '1.000', view = '0', state_vr = '0', state_rt = 'yes', state_dlss_available = 'yes', state_dlss = 'on', state_sun = 'on',
    state_sun_casters = '548', state_sun_shapes = '142', state_sun_cutouts = '212', state_sun_overflow = '0',
    state_bounce = 'on', state_bounce_lamps = '7', state_traced = 'off', state_world = '1920x1080', state_window = '1920x1080' };
-- The renderer's grammar for what the panel sends (look_settings.cpp); anything else is refused (0).
local SWITCH = { vsync = 'vsync', detail = 'detail', aniso = 'aniso', ['dlss effects'] = 'dlss_effects', sun = 'sun',
    ['sun cutouts'] = 'sun_cutouts', ['sun characters'] = 'sun_characters', ['sun pixel'] = 'bodies_pixel', ['sun own'] = 'sun_own',
    ['sun layers'] = 'sun_layers', ['sun gamelayers'] = 'sun_layers_drawn', ['sun everything'] = 'sun_all', ['sun soft'] = 'sun_soft', ['sun horizon'] = 'sun_horizon',
    ['sun bounce'] = 'sun_bounce', ['bounce lamps'] = 'bounce_lamps', ['bounce ours'] = 'bounce_ours', ao = 'ao',
    ['ao bodies'] = 'ao_bodies', ['ao view'] = 'ao_view', lamps = 'lamps_own', ['lamps place'] = 'lamps_place',
    ['lamps add'] = 'lamps_add', ['lamps body'] = 'lamps_body', ['lamps single'] = 'lamps_single', ['lamps crystals'] = 'lamps_crystals',
    ['lamps windows'] = 'lamps_windows', ['lamps plants'] = 'lamps_plants', ['lamps all'] = 'lamps_all',
    ['lamps indoors'] = 'lamps_indoors', ['lamps characters'] = 'lamps_marked', ['lamps balls'] = 'lamps_balls', traced = 'traced',
    ['traced mapscheck'] = 'material_check', ['bounce caves'] = 'bounce_caves', glows = 'glows', ['glows still'] = 'glows_still', ['glows lamps'] = 'lamp_halos',
    ['traced dome'] = 'traced_dome', ['traced regen'] = 'traced_regen', ['traced surfaces'] = 'traced_surfaces', ['traced screen'] = 'traced_screen', shafts = 'shafts',
    ['sun gearshine'] = 'gear_shine', ['sun stage'] = 'sun_stage', ['sun run'] = 'sun_run', ['sun tuning'] = 'sun_tuning', ['sun paint'] = 'scenery_paint', ['sun charambient'] = 'characters_ambient' };
local NUMBER = { sharpen = { 'sharpen', 0, 1 }, ['vr edge'] = { 'vr_edge', 0, 60 }, ['sun plantself'] = { 'plant_self', 0, 1 },
    ['sun rocksoft'] = { 'rock_soft', 0, 1 }, ['sun size'] = { 'sun_size', 0.1, 2 }, ['sun fadeheight'] = { 'sun_horizon_height', 2, 30 },
    ['sun tilt'] = { 'sun_tilt', -45, 45 }, ['sun hour'] = { 'sun_hour', 0, 24 }, ['sun daylength'] = { 'sun_day_minutes', 0.25, 10 }, night = { 'night', 0, 1 }, ['bounce strength'] = { 'bounce_strength', 0, 3 },
    ['bounce sky'] = { 'bounce_sky', 0, 3 }, ['bounce back'] = { 'bounce_back', 0, 1 }, ['bounce colour'] = { 'bounce_colour', 0, 1 }, ['bounce floor'] = { 'bounce_floor', 0, 1 },
    ['sun strength'] = { 'sun_strength', 0, 1 }, ['lamps indoorlight'] = { 'lamps_indoor_light', 0, 1 },
    ['bounce speed'] = { 'bounce_speed', 0.05, 1 }, ['bounce lampstrength'] = { 'bounce_lamp_strength', 0, 3 },
    ['bounce fill'] = { 'bounce_fill', 0, 3 }, ['bounce minimum'] = { 'min_light', 0, 3 }, ['bounce glowing'] = { 'glow_light', 0, 1 },
    ['sun darkness'] = { 'sun_darkness', -1, 1 }, ['sun characters shade'] = { 'sun_characters_shade', 0, 1 },
    ['sun paintshade'] = { 'paint_shade', 0, 1 }, ['ao strength'] = { 'ao_strength', 0, 1 }, ['ao radius'] = { 'ao_radius', 0.25, 4 },
    ['lamps strength'] = { 'lamp_strength', 0, 3 }, ['lamps reach'] = { 'lamp_reach', 1, 4 }, ['lamps size'] = { 'lamp_size', 0, 1 }, ['lamps far'] = { 'lamps_far', 1, 5 },
    ['lamps spells'] = { 'spell_light', 0, 3 }, ['lamps spellreach'] = { 'spell_reach', 3, 15 }, ['lamps halos'] = { 'halos', 0, 1 },
    ['traced bounces'] = { 'traced_bounces', 1, 3 }, ['traced characters'] = { 'traced_characters', 0.5, 3 },
    ['traced lamps'] = { 'traced_lamps', 0, 2 }, ['traced sky'] = { 'traced_sky', 0, 1 }, ['traced shine'] = { 'traced_shine', 0, 1 },
    ['traced rough'] = { 'traced_rough', 0.05, 1 }, ['traced water'] = { 'traced_water', 0, 1 },
    ['traced maps'] = { 'material_maps', 0, 3 },
    ['shafts strength'] = { 'shaft_strength', 0, 2 }, ['shafts fog'] = { 'air_fog', 0, 1 }, ['shafts streaks'] = { 'streaks', 0, 1 },
    mist = { 'mist', 0, 1 } };
local MODES = { off = 0, dlaa = 1, quality = 2, balanced = 3, performance = 4 };
local WORDS = { dlss = { 'dlss', MODES }, ['dlss vr'] = { 'vr_dlss', MODES }, upscaler = { 'upscaler', { auto = 0, dlss = 1, fsr = 2 } }, ['framegen by'] = { 'framegen_by', { auto = 0, dlss = 1, fsr = 2 } }, framegen = { 'framegen', { off = 0, ['2x'] = 1, ['3x'] = 2, ['4x'] = 3 } },
    ['dlss traced'] = { 'traced_dlss', { same = 0, dlaa = 1, quality = 2, balanced = 3, performance = 4 } },
    ['traced preset'] = { 'traced_preset', { default = 0, d = 1, e = 2, f = 3 } },
    ['traced view'] = { 'traced_view', { off = 0, direct = 1, bounced = 2, least = 3, meters = 4, albedo = 5, normal = 6 } },
    ['sun rock'] = { 'sun_rock', { round = 0, flat = 1 } },
    preset = { 'preset', { low = 1, medium = 2, high = 3, ultra = 4, off = 5 } },
    view = { 'view', { off = 0, motion = 1, error = 2, depth = 3, kind = 4, sun = 5, sunonly = 6, nosun = 7, bounce = 8, meters = 9,
        rays = 10, closed = 11, truth = 12, between = 13 } } };
local STARTS = setmetatable({}, { __mode = 'k' });   -- each stand-in renderer's start values (for "defaults", default_<key>)
local function model_take(m, line)
    if line == 'defaults' then for k, v in pairs(STARTS[m] or {}) do m[k] = v; end return 1; end
    if line == 'helper on' then m.state_helper = 'starting'; return 1; end
    if line == 'on' or line == 'off' then m.look = line == 'on' and '1' or '0'; return 1; end
    local head, last = line:match('^(.-) (%S+)$');
    if not head then return 0; end
    if SWITCH[head] and (last == 'on' or last == 'off') then m[SWITCH[head]] = last == 'on' and '1' or '0'; return 1; end
    local n, v = NUMBER[head], tonumber(last);
    if n and v and v >= n[2] and v <= n[3] then m[n[1]] = ('%.3f'):format(v); return 1; end
    local w = WORDS[head];
    if w and w[2][last] then m[w[1]] = tostring(w[2][last]); return 1; end
    if head == 'world' then
        local size = last == 'game' and 0 or last == 'screen' and 100 or tonumber(last);
        if size and size >= 0 and size <= 200 then m.world = tostring(size); return 1; end
    end
    return 0;
end
-- One view at a time (look_settings.cpp): a view, a Path Tracing View or AO Only sets the others back.
local function model_send(m, line)
    if model_take(m, line) ~= 1 then return 0; end
    if line:find('^view ') then m.traced_view, m.ao_view = '0', '0';
    elseif line:find('^traced view ') and line ~= 'traced view off' then m.view, m.ao_view = '0', '0';
    elseif line == 'ao view on' then m.view, m.traced_view = '0', '0'; end
    return 1;
end

-- A fresh copy of xiris on the stand-in renderer `m`, with `name` logged in (false: nobody yet; h.name can change later).
local printed = {};
local function start(m, name)
    local h = { m = m, sent = {}, cb = {}, out = {}, calls = {}, click = {}, slide = {}, release = nil, last = nil, disabled = 0,
        stack = {}, selected = {}, tab_off = {}, vr_sent = {}, headset = nil, rclick = nil };
    if name == nil then h.name = 'Zulu'; elseif name then h.name = name; end
    local memory = {
        GetPlayer = function() return { GetLoginStatus = function() return h.name and 2 or 0; end }; end,
        GetParty = function() return { GetMemberName = function() return h.name or ''; end }; end,
    };
    if not STARTS[m] then local s = {}; for k, v in pairs(m) do s[k] = v; end STARTS[m] = s; end
    local function item(name) h.last = name; h.calls[#h.calls + 1] = name; return h.disabled == 0; end
    local gui = setmetatable({
        Begin = function(name) h.calls[#h.calls + 1] = 'Begin ' .. name; return true; end,
        BeginTabItem = function(name, _, flags)
            h.calls[#h.calls + 1] = 'Tab ' .. name; h.tab_off[name] = h.disabled > 0;
            if flags == 2 then h.selected[#h.selected + 1] = name; end
            return true;
        end,
        BeginDisabled = function(d) h.stack[#h.stack + 1] = d and 1 or 0; h.disabled = h.disabled + (d and 1 or 0); end,
        EndDisabled = function() h.disabled = h.disabled - table.remove(h.stack); end,
        Checkbox = function(name, v) if item(name) and h.click[name] then v[1] = not v[1]; return true; end return false; end,
        SliderFloat = function(name, v) if item(name) and h.slide[name] then v[1] = h.slide[name]; return true; end return false; end,
        RadioButton = function(name) return item(name) and h.click[name] == true; end,
        Button = function(name) return item(name) and h.click[name] == true; end,
        BeginCombo = function(name) item(name); return true; end,
        Selectable = function(name) return item(name) and h.click[name] == true; end,
        IsItemDeactivatedAfterEdit = function() return h.release ~= nil and h.last == h.release; end,
        IsItemClicked = function(button) return button == 1 and h.rclick ~= nil and h.last == h.rclick and h.disabled == 0; end,
        TextUnformatted = function(s) h.out[#h.out + 1] = s; end,
        TextWrapped = function(s) h.out[#h.out + 1] = s; end,
        TextDisabled = function(s) h.out[#h.out + 1] = s; end,
    }, { __index = function() return function() return true; end; end });
    local fake = {
        send = function(line) h.sent[#h.sent + 1] = line; return model_send(m, line); end,
        values = function(buf)
            local s = 'format=1\n';
            for k, v in pairs(m) do s = s .. k .. '=' .. v .. '\n'; end
            for k, v in pairs(STARTS[m] or {}) do if m[k] ~= v then s = s .. 'default_' .. k .. '=' .. v .. '\n'; end end
            ffi.copy(buf, s);
            return #s;
        end,
        -- The renderer's VR settings (xi12_vr_command, xi12_vr_settings): only once h.headset holds them (VR configured).
        vr_send = function(line)
            h.vr_sent[#h.vr_sent + 1] = line;
            if not h.headset then return 0; end
            local k, v = line:match('^(%S+) (%S+)$');
            if k and h.headset[k] ~= nil then h.headset[k] = tonumber(v); end
            return 1;
        end,
        vr_get = function(buf)
            if not h.headset then return 0; end
            for k, v in pairs(h.headset) do buf[0][k] = v; end
            return 1;
        end,
    };
    local env = setmetatable({
        addon = {}, xiris_fake = fake, ImGuiTabItemFlags_SetSelected = 2,
        AshitaCore = { GetInstallPath = function() return tmp; end, GetMemoryManager = function() return memory; end },
        ashita = { events = { register = function(event, _, fn) h.cb[event] = fn; end },
            fs = { exists = function() return true; end, create_dir = function() end,
                get_dir = function(folder)
                    local list, p = {}, io.popen('dir /b "' .. folder .. '*.txt" 2>nul');
                    for l in p:lines() do list[#list + 1] = l; end
                    p:close();
                    return list;
                end } },
        print = function(s) printed[#printed + 1] = s; end,
        require = function(name)
            if name == 'imgui' then return gui; end
            if name == 'common' then return {}; end
            return require(name);
        end,
    }, { __index = _G });
    local chunk = assert(loadfile(root .. '/addons/xiris/xiris.lua'));
    setfenv(chunk, env);
    chunk();
    h.cb.load();
    return h;
end
local function frame(h, click, slide, release, rclick)
    h.click, h.slide, h.release, h.rclick, h.calls, h.out, h.tab_off = click or {}, slide or {}, release, rclick, {}, {}, {};
    h.cb.d3d_present();
    check(h.disabled == 0 and #h.stack == 0, 'every disabled block is closed');
end
local function settle(h) wait_ms(300); frame(h); end   -- the panel reads the renderer again (every 250 ms)
local function shown(h, text) for _, s in ipairs(h.out) do if s:find(text, 1, true) then return true; end end return false; end
local function command(h, text) local e = { command = text, blocked = false }; h.cb.command(e); return e.blocked; end
local function copy(t) local c = {}; for k, v in pairs(t) do c[k] = v; end return c; end
local function clicked(h, label) local n = #h.sent; frame(h, { [label] = true }); return #h.sent > n and h.sent[#h.sent] or nil; end

-- 1. Nothing saved: nothing is sent at start; /xiris opens and closes the panel; other commands are left alone.
local m = copy(START);
local h = start(m);
frame(h); wait_ms(600); frame(h);
check(#h.sent == 0, 'nothing saved: nothing sent at start');
check(not command(h, '/look ui') and not command(h, '/xirisx'), 'other commands are not taken');
check(command(h, '/xiris'), '/xiris is taken');
frame(h);
check(has(h.calls, 'Begin XIris'), '/xiris opens the panel');
for _, name in ipairs({ 'Display', 'Upscaling', 'Sun & Moon', 'GI', 'Shadows & AO', 'Local Lights', 'Path Tracing', 'Effects', 'Diagnostics', 'VR' }) do
    check(has(h.calls, 'Tab ' .. name), 'the ' .. name .. ' tab is there');
end
check(h.tab_off['VR'] and not h.tab_off['Display'], 'in flat: the VR tab is there, greyed');
for _, gone in ipairs({ 'Eye adaptation', 'Eyes adapt to brightness', 'Smooth sun and moon', 'Shadows wait while you stand still',
        'Sun\'s path across the sky', 'Lowest sun for shadows', 'Smooth motion' }) do
    check(not has(h.calls, gone), 'gone from the panel: ' .. gone);
end
check(shown(h, 'Smooth motion: 44 of 44 of the game\'s routines'), 'smooth motion always on: its count shown');
-- Every row's label is drawn once: a click in this test (and a reader) can tell them apart.
local seen, twice = {}, nil;
for _, c in ipairs(h.calls) do if seen[c] and not c:find('^Tab ') then twice = c; end seen[c] = true; end
check(twice == nil, 'no label is drawn twice (' .. tostring(twice) .. ')');
-- 2. Flat: flat's DLSS modes; a mode; the mode in use sends nothing. The VR tab's rows are there but greyed.
check(clicked(h, 'Quality##dlss') == 'dlss quality' and saved_has('dlss=2'), 'DLSS Quality: sent and saved');
check(clicked(h, 'Quality##dlss') == nil, 'clicking the mode in use sends nothing');
check(has(h.calls, 'Quality##vr_dlss') and has(h.calls, 'Recenter View') and shown(h, 'VR only'), 'in flat: the VR tab\'s rows are shown');
local n_vr = #h.vr_sent;
check(clicked(h, 'Quality##vr_dlss') == nil and clicked(h, 'Spacewarp') == nil and clicked(h, 'Recenter View') == nil and #h.vr_sent == n_vr,
    'in flat: they are greyed and send nothing');
check(not shown(h, 'In VR: the headset sets the pace'), 'in flat: no headset notes on flat\'s rows');
-- 2b. The upscaler: a choice, sent and saved; with FSR in use the modes are FSR's (Native AA in DLAA's place).
check(clicked(h, 'AMD FSR') == 'upscaler fsr' and saved_has('upscaler=2'), 'the upscaler: FSR sent and saved');
m.state_upscaler = 'fsr'; settle(h);
check(has(h.calls, 'Native AA##dlss') and not has(h.calls, 'DLAA##dlss') and has(h.calls, 'Quality##dlss'), 'FSR in use: its modes');
check(clicked(h, 'Automatic') == 'upscaler auto' and saved_has('upscaler=0'), 'automatic again');
m.state_upscaler = 'dlss'; settle(h);
check(has(h.calls, 'DLAA##dlss') and not has(h.calls, 'Native AA##dlss'), 'DLSS in use: its modes');
-- 2c. Frame generation's maker: a choice, sent and saved; AMD's at work says so, and what cannot run says why.
check(clicked(h, 'AMD FSR Frame Generation') == 'framegen by fsr' and saved_has('framegen_by=2'), 'the frame generator: AMD\'s sent and saved');
m.framegen, m.state_framegen, m.state_framegen_made, m.state_framegen_by = '1', 'on', '1', 'fsr'; settle(h);
check(shown(h, 'Active (2x, AMD FSR).'), 'AMD\'s frame generation at work: said');
m.state_framegen_available, m.state_framegen_why = 'no', 'AMD\'s frame generation files are not beside the renderer'; settle(h);
check(shown(h, 'Frame Generation is unavailable: AMD\'s frame generation files are not beside the renderer.') and
    clicked(h, '3x') == nil, 'AMD\'s cannot run: said, and frame generation greyed');
m.state_framegen_available, m.state_framegen_by, m.state_framegen = nil, 'dlss', 'off'; settle(h);
check(clicked(h, 'Automatic (NVIDIA where it runs, else AMD)') == 'framegen by auto' and saved_has('framegen_by=0'), 'the frame generator: automatic again');
check(clicked(h, 'Off') == 'framegen off', 'frame generation off again');
m.state_framegen_made = nil; settle(h);
-- 3. VR: the VR tab works; what the headset does its own way is greyed with why on its line (flat's DLSS, vertical sync,
-- frame generation, path tracing's own upscaling); path tracing, sharpening and the effects mask work there too.
m.state_vr = '1'; settle(h);
check(not h.tab_off['VR'], 'in VR: the VR tab works');
check(clicked(h, 'Quality##dlss') == nil and shown(h, 'In VR: VR DLSS, on the VR tab'), 'in VR: flat\'s DLSS greyed, and why');
check(clicked(h, 'V-Sync') == nil and shown(h, 'In VR: the headset sets the pace'), 'in VR: vertical sync greyed, and why');
check(shown(h, 'Not in VR: use Spacewarp (the VR tab)') and shown(h, 'In VR: the VR tab\'s upscaling mode'),
    'in VR: frame generation and path tracing\'s own upscaling say why');
check(has(h.calls, 'Path Tracing') and has(h.calls, 'God Rays') and has(h.calls, 'Sharpening') and has(h.calls, 'Reduce Particle Ghosting'),
    'in VR: path tracing, sun streaks, sharpening and the effects mask are there');
check(clicked(h, 'Reduce Particle Ghosting') == 'dlss effects off' and clicked(h, 'Reduce Particle Ghosting') == 'dlss effects on',
    'in VR: the effects mask works');
check(clicked(h, 'Quality##vr_dlss') == 'dlss vr quality' and saved_has('vr_dlss=2'), 'in VR: a mode sent and saved');
frame(h, nil, { ['Lens Edge Optimization'] = 40 }, 'Lens Edge Optimization');
check(h.sent[#h.sent] == 'vr edge 40.000' and saved_num('vr_edge') == 40, 'in VR: the lens edge, saved when let go');
-- 3b. The headset's own settings (the retired XIris VR add-on's): greyed until the renderer has them; then a slider goes to
-- the renderer's VR channel and is saved there when let go, a switch at once, the buttons send their words.
check(clicked(h, 'Recenter View') == nil and #h.vr_sent == n_vr, 'in VR without the headset\'s settings: its rows wait');
h.headset = { ui_dist = 1.5, ui_size = 60, ui_down = 10, labelscale = 1, cursorscale = 1, level = 0, follow = 1, scale = 1,
    menu_width = 1920, menu_height = 1080 };
settle(h);
frame(h, nil, { ['Menu Distance'] = 3 });
check(h.vr_sent[#h.vr_sent] == 'ui_dist 3' and h.headset.ui_dist == 3, 'the menu distance: sent while dragged');
frame(h, nil, nil, 'Menu Distance');
check(h.vr_sent[#h.vr_sent] == 'save', 'and saved by the renderer when let go');
frame(h, nil, { ['Menu Resolution Width'] = 2560 }, 'Menu Resolution Width');
check(h.vr_sent[#h.vr_sent - 1] == 'menu_width 2560' and h.vr_sent[#h.vr_sent] == 'save', 'the menu width: whole pixels');
frame(h, { ['Keep Horizon Level'] = true });
check(h.vr_sent[#h.vr_sent - 1] == 'level 1' and h.vr_sent[#h.vr_sent] == 'save', 'a switch: sent and saved at once');
frame(h, { ['Recenter View'] = true });
check(h.vr_sent[#h.vr_sent] == 'recenter', 'Recenter View');
frame(h, { ['Restart Headset Program'] = true });
check(h.vr_sent[#h.vr_sent - 1] == 'save' and h.vr_sent[#h.vr_sent] == 'restart', 'restart the headset program');
check(not saved():find('headset', 1, true) and not saved():find('ui_dist', 1, true), 'the panel\'s file keeps none of them');
-- 3c. The retired add-on's commands: /xirisvr opens the VR tab; its setting lines go to the renderer, saved.
command(h, '/xiris'); frame(h);
check(command(h, '/xirisvr'), '/xirisvr is taken');
frame(h); frame(h);
check(has(h.calls, 'Begin XIris') and h.selected[#h.selected] == 'VR', '/xirisvr opens the panel on the VR tab');
check(command(h, '/xirisvr ui_down 20') and h.vr_sent[#h.vr_sent - 1] == 'ui_down 20' and h.vr_sent[#h.vr_sent] == 'save',
    '/xirisvr ui_down 20: sent and saved');
check(command(h, '/xirisvr recenter') and h.vr_sent[#h.vr_sent] == 'recenter', '/xirisvr recenter');
check(command(h, '/xiris recenter') and h.vr_sent[#h.vr_sent] == 'recenter', '/xiris recenter');
h.selected = {};
m.state_vr = '0'; settle(h);
-- 3d. The quality preset: a pick sends it and is remembered, and the panel's own saved copies of what a preset sets are
-- forgotten (the next start gives the preset, then what is changed after it).
check(has(h.calls, 'Quality Preset') and clicked(h, 'Maximum Level of Detail (LOD)') == 'detail off' and saved_has('detail=0'),
    'a setting a preset sets, changed and saved');
check(clicked(h, 'High') == 'preset high' and saved_has('preset=3') and not saved():find('\ndetail=', 1, true),
    'a preset: sent, remembered, the saved detail forgotten');
-- 4. A switch sends and is saved; what needs it is greyed while it is off and comes back with it.
check(clicked(h, 'Ray-Traced Sun & Moon Shadows') == 'sun off' and saved_has('sun=0'), 'the sun off: sent and saved');
settle(h);
check(clicked(h, 'Foliage & Fence Shadows') == nil and clicked(h, 'Global Illumination (GI)') == nil, 'what needs the sun is greyed');
check(shown(h, 'Needs Ray-Traced Sun & Moon Shadows and Enhanced Sun & Moon Lighting'), 'and the lighting tabs say what they need');
check(clicked(h, 'Ray-Traced Sun & Moon Shadows') == 'sun on', 'the sun on again');
settle(h);
check(clicked(h, 'Foliage & Fence Shadows') == 'sun cutouts off' and saved_has('sun_cutouts=0'), 'then its rows work: trees and fences off');
check(clicked(h, 'Foliage & Fence Shadows') == 'sun cutouts on', 'and on');
-- 5. A slider sends while dragged and is saved once let go.
frame(h, nil, { ['Skylight Intensity'] = 150 });
check(h.sent[#h.sent] == 'bounce sky 1.500' and saved_num('bounce_sky') ~= 1.5, 'a drag sends, not saved yet');
frame(h, nil, nil, 'Skylight Intensity');
check(saved_num('bounce_sky') == 1.5, 'let go: saved');
frame(h, nil, { ['Minimum Brightness'] = 300 }, 'Minimum Brightness');
check(h.sent[#h.sent] == 'bounce minimum 3.000', 'the minimum brightness goes up to 300 %');
-- 6. A list: a pick sends and is saved.
check(clicked(h, 'Flat') == 'sun rock flat' and saved_has('sun_rock=1'), 'a list pick: sent and saved');
check(clicked(h, 'Smooth') == 'sun rock round', 'and back');
-- 6b. Rows the renderer ignores with the settings in use are greyed: the older minimum light and GI in caves while
-- Ambient Light Through GI is on, Shadow Strength while Enhanced Sun & Moon Lighting is on (night and tilt need it),
-- Character AO without local lighting on characters.
local function slid(hh, label, v) local n = #hh.sent; frame(hh, nil, { [label] = v }); return #hh.sent > n and hh.sent[#hh.sent] or nil; end
check(slid(h, 'Minimum Light (Older Mode)', 50) == nil and clicked(h, 'GI in Caves & Indoor Zones') == nil,
    'with Ambient Light Through GI: the older minimum and GI in caves are greyed');
check(clicked(h, 'Ambient Light Through GI') == 'bounce ours off', 'ambient light through GI off'); settle(h);
check(slid(h, 'Minimum Light (Older Mode)', 50) == 'bounce floor 0.500' and clicked(h, 'GI in Caves & Indoor Zones') == 'bounce caves off'
    and slid(h, 'Minimum Brightness', 100) == nil, 'without it: they work, and Minimum Brightness is greyed');
check(clicked(h, 'GI in Caves & Indoor Zones') == 'bounce caves on' and clicked(h, 'Ambient Light Through GI') == 'bounce ours on', 'both on again');
settle(h);
check(slid(h, 'Shadow Strength', 50) == nil, 'Shadow Strength greyed with Enhanced Sun & Moon Lighting on');
check(clicked(h, 'Enhanced Sun & Moon Lighting') == 'sun own off', 'enhanced sun and moon lighting off'); settle(h);
check(slid(h, 'Shadow Strength', 50) == 'sun strength 0.500' and slid(h, 'Night Darkness', 80) == nil and slid(h, 'Sun & Moon Path Tilt', 20) == nil,
    'without it: Shadow Strength works; night darkness and the tilt are greyed');
check(clicked(h, 'Enhanced Sun & Moon Lighting') == 'sun own on', 'on again'); settle(h);
check(clicked(h, 'Local Lighting on Characters & Foliage') == 'lamps characters off', 'local lighting on characters off'); settle(h);
check(clicked(h, 'Character AO') == nil, 'Character AO greyed without it');
check(clicked(h, 'Local Lighting on Characters & Foliage') == 'lamps characters on', 'on again'); settle(h);
-- 6c. DLSS off with path tracing running on its own mode: the DLSS tab says whose it is.
m.dlss, m.state_dlss = '0', 'on'; settle(h);
check(shown(h, 'Active for Path Tracing (its own DLSS mode).'), 'DLSS used by path tracing alone: said');
m.dlss = '1'; settle(h);
-- 6d. In a zone with a sun and moon (Qufim's cave too), the indoor-zone rows say they don't work here.
m.state_zone_sky = '1'; settle(h);
check(shown(h, 'The two above don\'t work here: this zone has a sun and moon.'), 'outdoors: the indoor-zone rows say so');
m.state_zone_sky = '0'; settle(h);
check(not shown(h, 'The two above don\'t work here'), 'in an indoor zone: no such line');
-- 7. Checks are sent and never saved; the view row sends its view.
check(clicked(h, 'Show Light Sources') == 'lamps balls on' and not saved():find('lamps_balls', 1, true), 'a check: sent, not saved');
check(clicked(h, 'GI Light Probes##view') == 'view meters' and not saved():find('view', 1, true), 'the view row: "view meters", not saved');
settle(h);
check(shown(h, 'GI Light Probes: each probe as a dot'), 'the chosen view\'s colors are said under the list');
check(shown(h, 'Global Illumination') and shown(h, 'Motion & Depth'), 'the views in groups, each under its name');
for _, it in ipairs(R.VIEWS) do   -- every view the renderer has is in the list, and says what it shows
    check(it[1] == 0 or R.VIEW_KEYS[it[1]] ~= nil, 'a key for ' .. it[2]);
end
check(#R.VIEWS == 14, 'all 14 views listed');
check(clicked(h, 'Shadow Check##view') == 'view sun', 'the sun check view');
check(clicked(h, 'Motion Error##view') == 'view error', 'a motion pass view');
-- One view at a time: a Path Tracing View or AO Only puts the Lighting View back (the renderer does; the panel shows it).
settle(h);
check(clicked(h, 'Direct Light') == 'traced view direct' and m.view == '0', 'a Path Tracing View: the Lighting View back to Normal');
check(clicked(h, 'AO Only') == 'ao view on' and m.traced_view == '0', 'AO Only: the Path Tracing View back');
-- What a check turns on or off while it shows, as the renderer reports it.
m.check_on, m.check_off = 'Global Illumination (GI)', 'Path Tracing'; settle(h);
check(shown(h, 'Turned on while it shows: Global Illumination (GI).') and shown(h, 'Turned off while it shows: Path Tracing.'),
    'what the check holds is said');
m.check_on, m.check_off = '', ''; settle(h);
check(not shown(h, 'Turned on while it shows') and not shown(h, 'Turned off while it shows'), 'nothing held: nothing said');
-- One button turns every diagnostic off: the views (one word), the overlays and the comparison switches, none saved.
m.lamps_balls, m.sun_tuning, m.sun_run = '1', '0', '1'; settle(h);
local before_off = #h.sent;
frame(h, { ['Turn All Diagnostics Off'] = true });
local sent_off = {};
for i = before_off + 1, #h.sent do sent_off[#sent_off + 1] = h.sent[i]; end
check(#sent_off == 4 and has(sent_off, 'view off') and has(sent_off, 'lamps balls off') and has(sent_off, 'sun tuning on') and has(sent_off, 'sun run off')
    and m.ao_view == '0' and not saved():find('sun_tuning', 1, true), 'Turn All Diagnostics Off: every check back, nothing saved');
settle(h);
-- 8. Path tracing's own rows wait while it is off; with it on they work, each by what it needs.
check(clicked(h, 'Performance') == nil and clicked(h, 'Preset D') == nil, 'path tracing\'s rows are greyed while it is off');
check(clicked(h, 'Path Tracing') == 'traced on' and saved_has('traced=1'), 'path tracing on: sent and saved');
settle(h);
check(clicked(h, 'Preset D') == 'traced preset d', 'then its rows work');
-- AMD's Ray Regeneration: FSR's only (Ray Reconstruction's model is DLSS's only); where it does not run, the row says so.
check(clicked(h, 'AMD Ray Regeneration') == nil, 'AMD Ray Regeneration is greyed with DLSS');
m.state_upscaler = 'fsr'; settle(h);
check(clicked(h, 'Preset E') == nil, 'with FSR: Ray Reconstruction\'s model greyed');
check(clicked(h, 'AMD Ray Regeneration') == 'traced regen on' and saved_has('traced_regen=1'), 'and AMD Ray Regeneration works, saved');
m.state_regen = 'unavailable'; settle(h);
check(shown(h, 'AMD Ray Regeneration does not run here'), 'where it does not run, the row says so');
check(clicked(h, 'AMD Ray Regeneration') == 'traced regen off' and saved_has('traced_regen=0'), 'and off again');
m.state_regen = nil; m.state_upscaler = nil; settle(h);
frame(h, nil, { ['Surface Roughness'] = 50 });
check(h.sent[#h.sent] ~= 'traced rough 0.500', 'the roughness waits for some shine');
frame(h, nil, { ['Reflection Strength'] = 25 }, 'Reflection Strength'); settle(h);
frame(h, nil, { ['Surface Roughness'] = 50 });
check(h.sent[#h.sent] == 'traced rough 0.500', 'and works with it');
-- 9. While path tracing runs: what it does its own way is greyed and says why; what acts in part says so.
check(clicked(h, 'Character AO') == 'ao bodies off', 'contact shading on characters works while path tracing does not run');
check(clicked(h, 'Character AO') == 'ao bodies on', 'and on again');
m.state_traced = 'on'; settle(h);
check(clicked(h, 'Character AO') == nil and shown(h, 'Path Tracing shades them itself'), 'running: on characters too is greyed, with why');
check(clicked(h, 'Reduce Particle Ghosting') == nil and shown(h, 'Not used by Ray Reconstruction'), 'and DLSS\'s effects mask');
m.state_upscaler = 'fsr'; settle(h);   -- with FSR, path tracing's picture goes through FSR, which takes the effects mask
check(clicked(h, 'Reduce Particle Ghosting') ~= nil and not shown(h, 'Not used by Ray Reconstruction'), 'with FSR the effects mask works');
check(clicked(h, 'Reduce Particle Ghosting') ~= nil, 'and back');
m.state_upscaler = nil; settle(h);
check(clicked(h, 'Ambient Occlusion (AO)') == nil and shown(h, 'Path Tracing shades corners itself'), 'running: AO greyed, with why');
check(shown(h, 'Partly: the light probes\' share only'), 'a row that acts in part says so (GI\'s color bleeding)');
m.state_traced = 'not in caves and indoor zones that keep the game\'s light'; settle(h);
check(shown(h, 'Not running: not in caves and indoor zones that keep the game\'s light.'), 'asked for but not running: says why');
check(clicked(h, 'Character AO') == 'ao bodies off', 'and nothing is greyed for it there');
check(clicked(h, 'Character AO') == 'ao bodies on', 'on again');
m.state_traced = 'off';
check(clicked(h, 'Path Tracing') == 'traced off', 'path tracing off again');
-- 10. The Shade tab's reset puts the shade back; the diagnostics stay on their own tab.
check(clicked(h, 'Apply My Shadow Darkness') == 'sun tuning off' and not saved():find('sun_tuning', 1, true), 'use my tuning off: sent, not saved');
settle(h);
local before_reset = #h.sent;
frame(h, { ['Reset Shadow Darkness (0%, 0%)'] = true });
local sent_reset = {};
for i = before_reset + 1, #h.sent do sent_reset[#sent_reset + 1] = h.sent[i]; end
check(#sent_reset == 2 and has(sent_reset, 'sun darkness 0.000') and has(sent_reset, 'sun characters shade 0.000')
    and saved_num('sun_darkness') == 0, 'the reset sends the start and saves it, the check left as it is');
check(clicked(h, 'Apply My Shadow Darkness') == 'sun tuning on', 'the check back on, on its own tab');
-- 11. What this machine cannot do: no DLSS modes, no ray tracing, each with its reason.
m.state_dlss_available, m.state_dlss_why = 'no', 'not an NVIDIA graphics card';
m.state_rt, m.state_rt_why = 'no', 'this graphics card or its driver cannot ray trace'; settle(h);
check(shown(h, 'DLSS is unavailable: not an NVIDIA graphics card.'), 'no DLSS here: says why');
m.state_fsr_available, m.state_fsr_why = 'no', 'AMD\'s FSR files are not beside the renderer'; settle(h);
check(shown(h, 'FSR is unavailable: AMD\'s FSR files are not beside the renderer.'), 'no FSR here: says why');
m.state_fsr_available = 'unknown';
check(shown(h, 'Ray tracing is unavailable: this graphics card or its driver cannot ray trace.') and clicked(h, 'Ray-Traced Sun & Moon Shadows') == nil,
    'no ray tracing here: says why, and the lighting is greyed');
m.state_dlss_available, m.state_rt = 'yes', 'yes';
-- 12. The second program stopped: a button asks it to start again.
m.state_helper = 'stopped'; settle(h);
check(shown(h, 'Ray-traced lighting and upscaling have stopped.') and clicked(h, 'Restart Lighting & Upscaling') == 'helper on', 'start them again');
-- Its file missing: where it belongs, and the button (a copied file starts). Another version's: what to do, no button.
m.state_helper, m.state_helper_why = 'stopped', 'missing'; settle(h);
check(shown(h, 'xiris-helper.exe is not in the xiris folder') and clicked(h, 'Restart Lighting & Upscaling') == 'helper on',
    'a missing helper: said where it belongs, and the button');
m.state_helper, m.state_helper_why = 'stopped', 'other version'; settle(h);
check(shown(h, 'from different XIris versions') and not shown(h, 'restart by themselves') and clicked(h, 'Restart Lighting & Upscaling') == nil,
    'another version\'s helper: said, and no button');
m.state_helper, m.state_helper_why = 'starting', '';
-- 13. /xiris <tab> opens the panel on that tab, once.
command(h, '/xiris'); frame(h);
check(command(h, '/xiris lamps'), '/xiris lamps is taken');
frame(h); frame(h);
check(has(h.calls, 'Begin XIris') and #h.selected == 1 and h.selected[1] == 'Local Lights', '/xiris lamps opens on Local Lights, once');
check(command(h, '/xiris gi'), '/xiris gi is taken');
frame(h); frame(h);
check(#h.selected == 2 and h.selected[2] == 'GI', 'a new tab word: /xiris gi opens on GI');
-- 13b. Show frame rate: kept by the panel (nothing sent), remembered; a small window with the rate; /xiris fps switches it.
local function rate_shown(hh) for _, s in ipairs(hh.out) do if s:match('^FPS %d+') then return true; end end return false; end
local before = #h.sent;
frame(h, { ['FPS Counter'] = true });
check(#h.sent == before and saved_has('show_fps=1'), 'show frame rate: remembered, nothing sent');
wait_ms(600); frame(h);
check(has(h.calls, 'Begin ##xiris_fps') and rate_shown(h), 'the frame rate is drawn');
local function line_shown(hh, text) for _, s in ipairs(hh.out) do if s:find(text, 1, true) then return true; end end return false; end
m.state_shown, m.state_shown_fps = 'fg', '140';
wait_ms(600); frame(h);
check(line_shown(h, '\nFG 140'), 'with frame generation: the frames shown under the game\'s (FG)');
m.state_shown, m.state_shown_fps = 'sw', '90';
wait_ms(600); frame(h);
check(line_shown(h, '\nSW 90'), 'with spacewarp: the headset\'s pictures (SW)');
m.state_shown, m.state_shown_fps = '', '0';

check(command(h, '/xiris fps') and saved_has('show_fps=0'), '/xiris fps switches it off');
frame(h);
check(not has(h.calls, 'Begin ##xiris_fps') and #h.sent == before, 'and it is gone; still nothing sent');
check(command(h, '/xiris fps') and saved_has('show_fps=1'), 'and on again');
-- 14. Every command sent is the renderer's; nothing went to the chat.
local refused = 0;
for _, line in ipairs(h.sent) do if model_send({}, line) == 0 then refused = refused + 1; end end
check(refused == 0, 'the renderer takes every command the panel sent');
-- 15. The next start sends what was saved, once, in order (what shapes the sun before the sun, DLSS last); keys the panel
-- no longer has are passed over.
write_file(settings, saved() .. 'eyes=1\nsun_smooth=0\nsun_hold=1\n');
local h2 = start(copy(START));
frame(h2); wait_ms(600); frame(h2);
local at = {};
for i, v in ipairs(h2.sent) do at[v] = at[v] or i; end
check(at['sun cutouts on'] and at['sun on'] and at['sun cutouts on'] < at['sun on'] and at['traced off'] and at['dlss quality']
    and at['traced off'] < at['dlss quality'] and at['sun rock round'], 'the next start sends the saved settings, in order');
check(not at['eyes on'] and not at['sun smooth off'] and not at['sun hold on'], 'nothing for what the panel no longer offers');
local n2 = #h2.sent; wait_ms(600); frame(h2);
check(#h2.sent == n2, 'only once');
-- 16. The developer add-on's settings come over once, its values first; not again after that.
os.remove(settings);
write_file(dev_options, '-- xirisdev\nlamp_strength=1.250\ntraced=1\nsun_hold=0\neyes=0\nlamps_balls=1\n');
local h3 = start(copy(START));
check(saved_has('lamp_strength=1.250') and saved_has('traced=1') and saved_has('imported=1') and not saved():find('sun_hold', 1, true)
    and not saved():find('lamps_balls', 1, true), 'the developer add-on\'s settings come over (what the panel keeps)');
frame(h3); wait_ms(600); frame(h3);
check(has(h3.sent, 'lamps strength 1.250') and has(h3.sent, 'traced on'), 'and are sent at start');
write_file(dev_options, 'lamp_strength=2.000\n');
start(copy(START));
check(saved_has('lamp_strength=1.250'), 'only once');
-- 17. A right-click puts one setting back to its start value (the renderer lists it as default_<key>) and forgets it;
-- a setting at its start value sends nothing. Reset to Defaults asks first, then puts every setting back ("defaults")
-- and keeps no setting saved; the next start sends nothing.
command(h3, '/xiris'); frame(h3);
frame(h3, nil, { Sharpening = 80 }, 'Sharpening');
check(h3.m.sharpen == '0.800' and saved_num('sharpen') == 0.8, 'a slider moved, and saved');
settle(h3);
local n3 = #h3.sent;
frame(h3, nil, nil, nil, 'Sharpening');
check(#h3.sent == n3 + 1 and h3.sent[#h3.sent] == 'sharpen 0.300' and h3.m.sharpen == '0.300' and not saved():find('sharpen', 1, true),
    'a right-click: back to its start value, no longer saved');
settle(h3); n3 = #h3.sent;
frame(h3, nil, nil, nil, 'Sharpening'); frame(h3, nil, nil, nil, 'Anisotropic Filtering (16x)');
check(#h3.sent == n3, 'a setting at its start value: a right-click sends nothing');
check(clicked(h3, 'Quality##dlss') == 'dlss quality' and saved_has('dlss=2'), 'a DLSS mode picked, and saved');
settle(h3);
frame(h3, nil, nil, nil, 'Quality##dlss');
check(h3.sent[#h3.sent] == 'dlss dlaa' and h3.m.dlss == '1' and not saved():find('\ndlss=', 1, true) and not saved():find('^dlss='),
    'a right-click on a DLSS mode: back to the start mode');
check(h3.m.lamp_strength == '1.250' and h3.m.traced == '1', '(what came over from the developer add-on still in place)');
frame(h3, { ['Reset to Defaults'] = true });
check(h3.sent[#h3.sent] ~= 'defaults' and saved_has('lamp_strength=1.250'), 'Reset to Defaults asks first: nothing yet');
frame(h3, { ['Cancel##xiris_reset'] = true });
check(h3.sent[#h3.sent] ~= 'defaults' and saved_has('lamp_strength=1.250'), 'Cancel: nothing');
frame(h3, { ['Reset Everything##xiris_reset'] = true });
check(h3.sent[#h3.sent] == 'defaults' and h3.m.lamp_strength == STARTS[h3.m].lamp_strength and h3.m.traced == '0',
    'Reset Everything: every setting back to its start value');
check(not saved():find('lamp_strength', 1, true) and not saved():find('traced', 1, true), 'and no setting saved');
local h4 = start(copy(START));
frame(h4); wait_ms(600); frame(h4);
check(#h4.sent == 0, 'and the next start sends nothing');
-- 18. A start with the frame rate remembered shows it with the panel closed, and sends nothing for it.
write_file(settings, 'show_fps=1\nimported=1\n');
local h5 = start(copy(START));
frame(h5); wait_ms(600); frame(h5);
check(#h5.sent == 0 and has(h5.calls, 'Begin ##xiris_fps') and not has(h5.calls, 'Begin XIris') and rate_shown(h5),
    'the frame rate remembered: shown at the next start, the panel closed, nothing sent');
-- 19. Several games at once (multiboxing), four here: each panel keeps its own game's settings and saves for its own
-- character; a change in one reaches no other game and no other file. A character with no file of their own starts from
-- the old shared settings.txt.
local names = { 'Alpha', 'Bravo', 'Charlie', 'Delta' };
write_file(shared, 'sharpen=0.500\nimported=1\n');
local games = {};
for i, name in ipairs(names) do games[i] = start(copy(START), name); end
for _, g in ipairs(games) do frame(g); end
for i, g in ipairs(games) do
    check(g.m.sharpen == '0.500' and saved(names[i]):find('sharpen=0.500', 1, true), names[i] .. ': the old shared settings at the first login');
end
command(games[2], '/xiris'); frame(games[2]);
check(clicked(games[2], 'V-Sync') == 'vsync on' and saved('Bravo'):find('vsync=1', 1, true), 'Bravo\'s change: Bravo\'s game and file');
for _, i in ipairs({ 1, 3, 4 }) do
    frame(games[i]);
    check(games[i].m.vsync == '0' and not saved(names[i]):find('vsync', 1, true), names[i] .. ': untouched by Bravo\'s change');
end
-- The next start of all four: each game gets its own character's settings.
for i, name in ipairs(names) do write_file(char_file(name), ('sharpen=%.3f\nimported=1\n'):format(i / 10)); end
for i, name in ipairs(names) do games[i] = start(copy(START), name); end
for i, g in ipairs(games) do
    frame(g);
    check(g.m.sharpen == ('%.3f'):format(i / 10) and #g.sent == 1, names[i] .. ': their own settings at the next start');
end
-- 20. Nobody logged in yet: changes apply, are not saved, and the panel says so; at login the character's settings are
-- sent; at a switch to another character every setting goes back to its start value first, then theirs.
write_file(char_file('Echo'), 'sharpen=0.700\nimported=1\n');
write_file(char_file('Foxtrot'), 'dlss=3\nimported=1\n');
local he = start(copy(START), false);
command(he, '/xiris'); frame(he);
check(shown(he, 'Changes apply at once. Log in to save them for your character.') and not has(he.calls, 'Copy From##xiris_copy'),
    'before login: said, nothing to copy');
check(clicked(he, 'V-Sync') == 'vsync on' and not saved('Echo'):find('vsync', 1, true), 'before login: applied, not saved');
he.name = 'Echo'; wait_ms(600); frame(he);
check(he.m.sharpen == '0.700' and shown(he, 'Settings for Echo.') and not has(he.sent, 'defaults'), 'at login: Echo\'s settings');
he.name = nil; wait_ms(600); frame(he);
check(he.m.sharpen == '0.700', 'logged out: the settings stay');
he.name = 'Foxtrot'; wait_ms(600); frame(he);
local at_defaults, at_dlss;
for i, line in ipairs(he.sent) do
    if line == 'defaults' then at_defaults = i; end
    if line == 'dlss balanced' then at_dlss = i; end
end
check(at_defaults and at_dlss and at_defaults < at_dlss and he.m.sharpen == START.sharpen and he.m.vsync == '0' and he.m.dlss == '3',
    'a switch: the start values, then Foxtrot\'s');
-- 21. Copy From: the other characters with saved settings in a list, the chosen one's settings taken after a question, at
-- once and in the file.
write_file(char_file('Golf'), 'vsync=1\nimported=1\n');
local hg = start(copy(START), 'Golf');
command(hg, '/xiris'); frame(hg);
check(hg.m.vsync == '1' and shown(hg, 'Settings for Golf.') and has(hg.calls, 'Copy From##xiris_copy') and has(hg.calls, 'Alpha')
    and has(hg.calls, 'Bravo') and has(hg.calls, 'Foxtrot') and not has(hg.calls, 'Golf'), 'Copy From: the other characters');
frame(hg, { Bravo = true });
check(shown(hg, 'Replace Golf\'s settings with Bravo\'s?') and hg.m.sharpen == START.sharpen, 'Bravo chosen; nothing taken yet');
frame(hg, { ['Copy Settings##xiris_copy'] = true }); frame(hg);
check(hg.m.sharpen == '0.200' and hg.m.vsync == '0' and has(hg.sent, 'defaults'), 'Copy: Bravo\'s settings, from the start values');
check(saved('Golf') == saved('Bravo') and saved('Bravo') == 'sharpen=0.200\nimported=1\n', 'and in Golf\'s file; Bravo\'s as it was');
-- 22. A zone the game could not load: said on the screen with the panel shut (read once a second), in the panel when
-- open, with a game of 2 GB.
local hz = start(copy(START), 'Juliett');
frame(hz);
check(not has(hz.calls, 'Begin ##xiris_notice'), 'no notice while the zone is loaded');
hz.m.state_zone_notice, hz.m.state_memory_notice = 'The game could not load this zone.', 'This game has 2 GB of memory to work with.';
wait_ms(1100); frame(hz);
check(has(hz.calls, 'Begin ##xiris_notice') and shown(hz, 'could not load this zone') and not has(hz.calls, 'Begin XIris'),
    'a lost zone: on the screen, panel shut');
command(hz, '/xiris'); frame(hz);
check(not has(hz.calls, 'Begin ##xiris_notice') and shown(hz, 'could not load this zone') and shown(hz, '2 GB of memory'),
    'the panel open: both in it');
command(hz, '/xiris'); hz.m.state_zone_notice = ''; wait_ms(1100); frame(hz);
check(not has(hz.calls, 'Begin ##xiris_notice'), 'a zone loaded again: gone');
check(#printed == 0, 'nothing is ever written to the chat');
os.execute('rmdir /s /q "' .. tmp .. '" >nul 2>nul');
print(('settings panel: %d checks passed'):format(tests));
