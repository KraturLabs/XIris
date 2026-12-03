-- The XIris settings panel's tabs and rows, shared by the Ashita add-on (addons/xiris) and the Windower one
-- (addons/windower/xiris): the same file in both folders (tests/xiris-addon-test.lua checks they are the same). Each host
-- draws the rows its own way; this file says what is in them, what each needs, and what it does under path tracing.
-- The commands are the renderer's (src/native/look_settings.cpp). Labels use the usual names for graphics settings;
-- every label is drawn once (Ashita tells rows apart by it), which the test checks.
local M = {}

local DLSS = { [0] = 'off', 'dlaa', 'quality', 'balanced', 'performance' }
local function onoff(v) return (tonumber(v) or 0) ~= 0 and 'on' or 'off' end
local function decimal(v) return ('%.3f'):format(tonumber(v) or 0) end
local function word(list, fallback) return function(v) return list[tonumber(v) or 0] or fallback end end
local function cmd(prefix, form) return function(v) return prefix .. ' ' .. form(v) end end
local switch = function(prefix) return cmd(prefix, onoff) end
local number = function(prefix) return cmd(prefix, decimal) end

-- Each setting: the command that sets it from the value as the renderer reports it.
M.COMMANDS = {
    look = function(v) return onoff(v) end,
    preset = cmd('preset', word({ 'low', 'medium', 'high', 'ultra', 'off' }, 'off')),
    world = function(v) v = tonumber(v) or 100; return 'world ' .. (v == 0 and 'game' or v == 100 and 'screen' or tostring(v)) end,
    vsync = switch('vsync'), detail = switch('detail'), aniso = switch('aniso'), sharpen = number('sharpen'),
    cel = switch('cel'), cel_outline = number('cel outline'), cel_width = number('cel width'), cel_detail = number('cel detail'),
    cel_fade = number('cel fade'), cel_shade = number('cel shade'), cel_tones = number('cel tones'),
    fps_limit = function(v) v = tonumber(v) or 1; return 'fps ' .. (v == 0 and 'off' or v == 1 and 'screen' or tostring(v)) end,
    fps_background = function(v) v = tonumber(v) or 0; return 'fps background ' .. (v == 0 and 'off' or tostring(v)) end,
    cutscene_speed = function(v) v = tonumber(v) or 1; return 'cutscene ' .. (v <= 1 and 'off' or tostring(v)) end,
    dlss = cmd('dlss', word(DLSS, 'off')), vr_dlss = cmd('dlss vr', word(DLSS, 'quality')), vr_edge = number('vr edge'), vr_spacewarp = switch('spacewarp'),
    dlss_effects = switch('dlss effects'), upscaler = cmd('upscaler', word({ [0] = 'auto', 'dlss', 'fsr' }, 'auto')),
    framegen = function(v) local n = tonumber(v) or 0; return 'framegen ' .. (n >= 1 and n <= 3 and (n + 1) .. 'x' or 'off') end,
    framegen_by = cmd('framegen by', word({ [0] = 'auto', 'dlss', 'fsr' }, 'auto')),
    sun = switch('sun'), sun_cutouts = switch('sun cutouts'), plant_self = number('sun plantself'),
    sun_characters = switch('sun characters'), bodies_pixel = switch('sun pixel'), sun_own = switch('sun own'),
    sun_rock = function(v) return 'sun rock ' .. ((tonumber(v) or 0) ~= 0 and 'flat' or 'round') end,
    rock_soft = number('sun rocksoft'), sun_layers = switch('sun layers'), sun_layers_drawn = switch('sun gamelayers'), sun_all = switch('sun everything'),
    sun_soft = switch('sun soft'), sun_size = number('sun size'), sun_horizon = switch('sun horizon'),
    sun_horizon_height = number('sun fadeheight'), sun_tilt = number('sun tilt'), night = number('night'),
    sun_bounce = switch('sun bounce'), bounce_strength = number('bounce strength'), bounce_sky = number('bounce sky'),
    bounce_back = number('bounce back'), bounce_colour = number('bounce colour'), bounce_speed = number('bounce speed'),
    bounce_floor = number('bounce floor'), bounce_caves = switch('bounce caves'),
    bounce_lamps = switch('bounce lamps'), bounce_lamp_strength = number('bounce lampstrength'),
    bounce_ours = switch('bounce ours'), bounce_fill = number('bounce fill'), min_light = number('bounce minimum'),
    glow_light = number('bounce glowing'),
    sun_darkness = number('sun darkness'), sun_strength = number('sun strength'), sun_characters_shade = number('sun characters shade'),
    paint_shade = number('sun paintshade'), ao = switch('ao'), ao_strength = number('ao strength'),
    ao_radius = number('ao radius'), ao_bodies = switch('ao bodies'),
    lamps_own = switch('lamps'), lamps_place = switch('lamps place'), lamps_add = switch('lamps add'),
    lamps_body = switch('lamps body'), lamps_single = switch('lamps single'), lamps_crystals = switch('lamps crystals'),
    lamps_windows = switch('lamps windows'), lamps_plants = switch('lamps plants'), lamps_all = switch('lamps all'),
    lamps_indoors = switch('lamps indoors'), lamps_indoor_light = number('lamps indoorlight'), lamps_marked = switch('lamps characters'),
    lamp_strength = number('lamps strength'), lamp_reach = number('lamps reach'), lamp_size = number('lamps size'),
    lamps_far = number('lamps far'),
    spell_light = number('lamps spells'), spell_reach = number('lamps spellreach'), halos = number('lamps halos'),
    traced = switch('traced'),
    traced_dlss = cmd('dlss traced', word({ [0] = 'same', 'dlaa', 'quality', 'balanced', 'performance' }, 'same')),
    traced_bounces = number('traced bounces'), traced_characters = number('traced characters'),
    traced_lamps = number('traced lamps'), traced_preset = cmd('traced preset', word({ [0] = 'default', 'd', 'e', 'f' }, 'default')),
    traced_sky = number('traced sky'), traced_dome = switch('traced dome'), traced_regen = switch('traced regen'), traced_shine = number('traced shine'),
    traced_rough = number('traced rough'), traced_surfaces = switch('traced surfaces'), traced_water = number('traced water'),
    traced_screen = switch('traced screen'), material_maps = number('traced maps'),
    shafts = switch('shafts'), glows = switch('glows'), glows_still = switch('glows still'), lamp_halos = switch('glows lamps'), shaft_strength = number('shafts strength'), air_fog = number('shafts fog'),
    streaks = number('shafts streaks'), mist = number('mist'), gear_shine = switch('sun gearshine'),
    -- diagnostics: sent, never remembered (on or off again at every start)
    traced_view = cmd('traced view', word({ [0] = 'off', 'direct', 'bounced', 'least', 'meters', 'albedo', 'normal' }, 'off')),
    ao_view = switch('ao view'), lamps_balls = switch('lamps balls'), sun_tuning = switch('sun tuning'),
    material_check = switch('traced mapscheck'), sun_stage = switch('sun stage'), sun_hour = number('sun hour'), sun_run = switch('sun run'),
    sun_day_minutes = number('sun daylength'),
    scenery_paint = switch('sun paint'), characters_ambient = switch('sun charambient'),
}
-- Kept by the panel itself and never sent to the renderer: the FPS counter (/xiris fps).
M.LOCAL = { show_fps = true }
-- The headset's own settings (the renderer's VR settings, kept in its vr-settings.ini, not here): the panel's key, the
-- setting's name there and whether it takes whole numbers. Sent through the VR channel, saved by the renderer.
M.HEADSET = { headset_ui_dist = { 'ui_dist' }, headset_ui_size = { 'ui_size' }, headset_ui_down = { 'ui_down' },
    headset_labelscale = { 'labelscale' }, headset_cursorscale = { 'cursorscale' }, headset_level = { 'level', true },
    headset_follow = { 'follow', true }, headset_scale = { 'scale' }, headset_menu_width = { 'menu_width', true },
    headset_menu_height = { 'menu_height', true } }
-- ... and its buttons: the lines each sends, in order.
M.HEADSET_ACTIONS = { headset_recenter = { 'recenter' }, headset_restart = { 'save', 'restart' } }
function M.headset_line(key, v)
    local h, n = M.HEADSET[key], tonumber(v) or 0
    return h[1] .. ' ' .. (h[2] and ('%d'):format(math.floor(n + 0.5)) or ('%.4g'):format(n))
end
-- The line over the tabs when the renderer's second program (lighting and upscaling) stopped, and whether its Restart
-- button can help: a missing file can be copied in and restarted; another version's refuses until the game restarts.
function M.helper_stopped(v)
    if v.state_helper_why == 'missing' then
        return 'Ray-traced lighting and upscaling have stopped: xiris-helper.exe is not in the xiris folder beside d3d8.dll. '
            .. 'Copy that folder there from the XIris download (or restore the file if your antivirus removed it), then press '
            .. 'Restart Lighting & Upscaling.', true
    elseif v.state_helper_why == 'other version' then
        return 'Ray-traced lighting and upscaling have stopped: xiris-helper.exe and d3d8.dll are from different XIris '
            .. 'versions. Close the game, copy both from one download, and start it again.', false
    end
    return 'Ray-traced lighting and upscaling have stopped. They restart by themselves within a minute.', true
end
-- A quality preset picked: the panel's own saved copies of what it sets (the renderer's preset_keys) are forgotten, so
-- the next start gives the preset, then only what is changed after it.
function M.after_preset(saved, values)
    for k in (values.preset_keys or ''):gmatch('[^,]+') do saved[k] = nil end
end
-- What is remembered, in the order it is sent at start: the quality preset first (a setting changed after it is sent
-- after it), what shapes the sun (its cut-outs, its characters, the tuning) before the sun, what path tracing needs before
-- path tracing, DLSS last.
M.ORDER = { 'look', 'preset', 'world', 'vsync', 'fps_limit', 'fps_background', 'cutscene_speed', 'detail', 'aniso', 'sharpen', 'cel', 'cel_outline', 'cel_width', 'cel_detail', 'cel_fade', 'cel_shade', 'cel_tones', 'sun_cutouts', 'sun_characters', 'sun_rock', 'rock_soft',
    'plant_self', 'sun_layers', 'sun_layers_drawn', 'sun_all', 'sun_size', 'sun_soft', 'sun_horizon_height', 'sun_horizon', 'sun_tilt', 'night',
    'bounce_strength', 'bounce_sky', 'bounce_back', 'bounce_colour', 'bounce_floor', 'bounce_speed', 'bounce_lamp_strength', 'bounce_lamps', 'bounce_caves',
    'bounce_fill', 'min_light', 'glow_light', 'bounce_ours', 'sun_bounce', 'lamp_strength', 'lamp_reach', 'lamp_size', 'lamps_far',
    'lamps_place', 'lamps_add', 'lamps_body', 'lamps_single', 'lamps_plants', 'lamps_crystals', 'lamps_windows', 'lamps_all',
    'lamps_indoor_light', 'lamps_indoors', 'lamps_marked', 'lamps_own', 'ao_strength', 'ao_radius', 'ao_bodies', 'bodies_pixel', 'dlss_effects',
    'traced_bounces', 'traced_characters', 'traced_lamps', 'traced_preset', 'traced_shine', 'traced_rough', 'traced_sky',
    'traced_dlss', 'traced', 'spell_light', 'spell_reach', 'paint_shade', 'air_fog', 'streaks', 'halos', 'mist', 'gear_shine',
    'traced_dome', 'traced_surfaces', 'traced_screen', 'traced_water', 'traced_regen', 'material_maps', 'ao', 'shaft_strength', 'shafts', 'glows_still', 'glows', 'lamp_halos', 'sun_own',
    'sun_strength', 'sun_darkness', 'sun_characters_shade', 'sun', 'upscaler', 'dlss', 'vr_dlss', 'vr_edge', 'vr_spacewarp', 'framegen_by', 'framegen', 'show_fps' }

-- The tabs: the word that opens each (/xiris <word>) and its title. The words stay as they were, so old shortcuts work;
-- TAB_WORDS adds the new names' words.
M.TABS = { { 'display', 'Display' }, { 'dlss', 'Upscaling' }, { 'sun', 'Sun & Moon' }, { 'bounce', 'GI' },
    { 'shade', 'Shadows & AO' }, { 'lamps', 'Local Lights' }, { 'traced', 'Path Tracing' }, { 'effects', 'Effects' },
    { 'experimental', 'Experimental' }, { 'checks', 'Diagnostics' }, { 'vr', 'VR', vr = true } }
M.TAB_WORDS = { upscaling = 'dlss', fsr = 'dlss', gi = 'bounce', shadows = 'shade', ao = 'shade', lights = 'lamps', pathtracing = 'traced', pt = 'traced',
    diagnostics = 'checks' }
-- The tab a word opens (its place in M.TABS), or nil.
function M.tab_of(w)
    w = M.TAB_WORDS[w] or w
    for i, t in ipairs(M.TABS) do if t[1] == w then return i end end
end

-- Row makers. A row: kind, key, label, help, and how it is shown: indent (under the row it needs), off (greyed: what
-- it needs is off), why (greyed while path tracing runs, and why), part (a note while path tracing runs: it acts only
-- in part), flat or vr (shown only there). Sliders show value * scale through fmt; `step` is the Windower panel's.
local function toggle(key, label, help, o) o = o or {}; o.kind, o.key, o.label, o.help = 'toggle', key, label, help; return o end
local function slider(key, label, lo, hi, fmt, scale, help, o)
    o = o or {}; o.kind, o.key, o.label, o.help, o.lo, o.hi, o.fmt, o.scale = 'slider', key, label, help, lo, hi, fmt, scale
    o.step = o.step or (hi - lo) / 20
    return o
end
local function choice(key, label, items, help, o) o = o or {}; o.kind, o.key, o.label, o.items, o.help = 'choice', key, label, items, help; return o end
local function heading(text) return { kind = 'heading', label = text } end
local function state(text) return text and { kind = 'state', label = text } or nil end
local PCT = '%.0f%%'
local CEL_VR = 'Flat screen only, not in VR'   -- (Cel Shading is drawn in the flat window pass)
local GATE = 'Off also turns Path Tracing off'

local function display(c)
    local upscaled = c.num('dlss') >= 2 or (c.pt and c.num('traced_dlss') >= 2)
    return {
        toggle('look', 'XIris Graphics', 'All of XIris\'s improvements to the picture. Off shows the game\'s original look, '
            .. 'for comparing; everything else waits while it is off, except V-Sync and Maximum LOD.'),
        choice('preset', 'Quality Preset', { { 5, 'Off (Game\'s Lighting)' }, { 1, 'Low' }, { 2, 'Medium' }, { 3, 'High' }, { 4, 'Ultra' } },
            'The lighting XIris adds, in one step. Off: the game\'s own (at start). Low: sun and moon shadows. '
            .. 'Medium: soft shadows, GI, local lights, AO. High: all lamps, soft lamp shadows, volumetric lighting. Ultra: '
            .. 'everything at its highest. DLSS and Path Tracing stay as you set them. Custom: changed since.', { none = 'Custom' }),
        toggle('vsync', 'V-Sync', 'Waits for the screen\'s refresh, so the picture never tears. Usually on with G-Sync; '
            .. 'Max FPS still sets the rate.', { vr_why = 'In VR: the headset sets the pace' }),
        choice('fps_limit', 'Max FPS', { { 0, 'Unlimited' }, { 1, 'Match Display' }, { 30, '30' }, { 60, '60' }, { 90, '90' },
            { 120, '120' }, { 144, '144' }, { 165, '165' }, { 240, '240' }, { 360, '360' } }, 'Caps the frame rate; the game '
            .. 'keeps its normal speed at any rate. Match Display: the refresh rate with V-Sync, a little under it without '
            .. '(for G-Sync). With Frame Generation it counts the frames shown. Outside the game world: 60 at most.'
            .. (c.vr and ' In VR: the headset\'s refresh.' or ''),
            { off = c.v.state_timing == 'off' }),
        state(c.v.state_timing == 'off' and ('The game keeps its own timing: ' .. (c.v.state_timing_why or '?') .. '.') or nil),
        choice('fps_background', 'Background FPS', { { 0, 'Same as Max FPS' }, { 15, '15 FPS' }, { 30, '30 FPS' }, { 60, '60 FPS' } },
            'The frame rate while another window is in front.', { indent = 1, off = c.v.state_timing == 'off' }),
        toggle('show_fps', 'FPS Counter', 'The game\'s FPS in a small box at the top left (it can be dragged); under it the '
            .. 'frames shown: FG with Frame Generation, SW with Spacewarp in VR. /xiris fps switches it too (Windower: //xiris fps).'),
        state(c.v.state_timing == 'on' and c.v.state_smooth and ('Smooth motion: ' .. c.v.state_smooth .. ' of the game\'s routines given each '
            .. 'frame\'s own share of time.') or nil),
        choice('cutscene_speed', 'Cutscene Speed', { { 1, 'Normal Speed' }, { 2, '2x Speed' }, { 3, '3x Speed' },
            { 4, '4x Speed' }, { 5, '5x Speed' }, { 6, '6x Speed' } }, 'Plays cutscenes faster: walking, talking and their '
            .. 'effects together. Their choice menus (answers, items shown, yes and no) stay at normal speed while open.',
            { off = c.v.state_timing == 'off' }),
        choice('world', 'Render Scale', { { 0, 'Game Resolution' }, { 50, '50%' }, { 75, '75%' },
            { 100, '100% (Window)' }, { 125, '125%' }, { 150, '150%' }, { 200, '200%' } },
            'The resolution the 3D world is drawn at, compared with your window. Lower is faster; above 100% is sharper and '
            .. 'slower. Menus and names are not affected.', { off = upscaled, vr_why = 'In VR: VR Render Scale and VR DLSS set it' }),
        state(not c.vr and upscaled and 'Set by DLSS while Quality, Balanced or Performance is on.' or nil),
        state(not c.vr and c.v.state_world and c.v.state_window and ('Render resolution %s, window %s.'):format(c.v.state_world, c.v.state_window) or nil),
        toggle('detail', 'Maximum Level of Detail (LOD)', 'Scenery always uses its most detailed models at any distance, '
            .. 'so trees, arches and gates no longer change shape as you move.'),
        state(c.v.state_detail == 'unavailable' and 'Only XIris\'s scenery: the game\'s own detail setting was not found in this game build.'
            or c.v.state_detail == 'changed' and 'Only XIris\'s scenery: another tool has changed the game\'s detail setting.' or nil),
        toggle('aniso', 'Anisotropic Filtering (16x)', 'Ground, roads and walls seen at a slant stay sharp instead of '
            .. 'blurring into the distance.'),
        slider('sharpen', 'Sharpening', 0, 100, PCT, 100, 'Edges and fine detail made crisper after upscaling. Menus and '
            .. 'names are not affected. 0%: off.'),
    }
end

-- The upscaler (the renderer's state_upscaler: the one in use) and its modes; mode 1 is DLSS's DLAA or FSR's Native AA
-- (a modes row's `dlaa`: that mode's name).
local function upscaler_of(c)
    local fsr = c.v.state_upscaler == 'fsr'
    return fsr, fsr and 'Native AA' or 'DLAA', (fsr and c.v.state_fsr_available or c.v.state_dlss_available) == 'no'
end
local function dlss(c)
    local s, rows = c.v.state_dlss or 'off', {}
    local function add(r) if r then rows[#rows + 1] = r end end
    local fsr, dlaa, blocked = upscaler_of(c)
    local chosen = c.num('upscaler')
    add(choice('upscaler', 'Upscaler', { { 0, 'Automatic' }, { 1, 'NVIDIA DLSS' }, { 2, 'AMD FSR' } }, 'Which upscaler runs the '
        .. 'modes below. Automatic: DLSS where it runs, else FSR. DLSS needs an NVIDIA RTX card; FSR runs on any card. Path '
        .. 'Tracing works with both.'))
    if c.v.state_dlss_available == 'no' and chosen ~= 2 then add(state('DLSS is unavailable: ' .. (c.v.state_dlss_why or '?') .. '.')) end
    if c.v.state_fsr_available == 'no' and chosen ~= 1 then add(state('FSR is unavailable: ' .. (c.v.state_fsr_why or '?') .. '.')) end
    add({ kind = 'modes', key = 'dlss', label = fsr and 'AMD FSR / Native AA' or 'NVIDIA DLSS / DLAA', off = blocked, dlaa = dlaa,
        help = dlaa .. ' smooths edges at full resolution. Quality, Balanced and Performance draw the world smaller and '
            .. 'upscale it for more FPS. Menus and names stay sharp.',
        vr_why = 'In VR: VR DLSS, on the VR tab' })
    if not c.vr and (c.v.state_fallback or '') ~= '' and c.num('dlss') >= 2 and tonumber(c.v.state_dlss_mode) ~= c.num('dlss') then
        add(state('Using ' .. dlaa .. ' instead: the world could not be drawn at this mode\'s size (' .. c.v.state_fallback .. ').'))
    end
    add(state(s == 'on' and (c.num('dlss') == 0 and 'Active for Path Tracing (its own DLSS mode).' or 'Active.')
        or s == 'making' and 'Starting (a few seconds the first time).' or s == 'stalled'
        and 'Paused: its last frame was refused; the plain picture until it recovers.' or s == 'failed'
        and 'Failed (code ' .. (c.v.state_dlss_code or '?') .. ').' or nil))
    if s == 'failed' then add({ kind = 'button', label = fsr and 'Retry FSR' or 'Retry DLSS', act = function(set) set(c.vr and 'vr_dlss' or 'dlss', c.num(c.vr and 'vr_dlss' or 'dlss')) end }) end
    add(toggle('dlss_effects', 'Reduce Particle Ghosting', 'The upscaler is told where spells, glows and particles changed '
        .. 'the picture this frame, so they don\'t smear or leave trails.', { why = not fsr and 'Not used by Ray Reconstruction' or nil }))
    local f = c.v.state_framegen or 'off'
    local fsr_fg = c.v.state_framegen_by == 'fsr'
    add(choice('framegen', 'Frame Generation', { { 0, 'Off' }, { 1, '2x' }, { 2, '3x' }, { 3, '4x' } }, '2, 3 or 4 times as '
        .. 'many frames reach the screen, made between the game\'s own (Max FPS counts the frames shown). Menus and names stay '
        .. 'sharp. NVIDIA\'s needs an RTX 40 card or newer (3x and 4x: RTX 50), with NVIDIA Reflex on while it runs; AMD\'s '
        .. 'FSR runs on any card, at 2x.', { off = c.v.state_framegen_available == 'no',
        vr_why = 'Not in VR: use Spacewarp (the VR tab)' }))
    add(choice('framegen_by', 'Frame Generator', { { 0, 'Automatic (NVIDIA where it runs, else AMD)' }, { 1, 'NVIDIA DLSS Frame Generation' },
        { 2, 'AMD FSR Frame Generation' } }, 'Who makes the frames. Automatic: NVIDIA\'s where it runs, else AMD\'s.',
        { indent = 1, vr_why = 'Not in VR: use Spacewarp (the VR tab)' }))
    if not c.vr then
        add(state(c.v.state_framegen_available == 'no' and ('Frame Generation is unavailable: ' .. (c.v.state_framegen_why or '?') .. '.') or nil))
        local most, asked = tonumber(c.v.state_framegen_most) or 0, tonumber(c.v.framegen) or 0
        add(state(c.on('framegen') and (f == 'on' and ('Active (' .. ((tonumber(c.v.state_framegen_made) or 1) + 1) .. 'x'
                .. (fsr_fg and ', AMD FSR).' or ').')
                .. (most > 0 and asked > most and (fsr_fg and ' AMD\'s makes 2x.' or (' This card makes ' .. (most + 1) .. 'x at most.')) or '')
                .. (c.v.state_framegen_vrr == '0' and ' No G-Sync on this screen: the frames follow its refresh.' or ''))
            or f == 'making' and 'Starting (a few seconds the first time).'
            or f == 'waiting' and 'Paused: no generated frame this frame (outside the game world, a diagnostic view, or the picture is changing).'
            or f == 'failed' and 'Failed (code ' .. (c.v.state_framegen_code or '?') .. '); showing the game\'s own frames.' or nil) or nil))
    end
    return rows
end

local function sun(c)
    local on, own = c.on('sun'), c.on('sun') and c.on('sun_own')
    local s = c.v.state_sun or 'off'
    local over = tonumber(c.v.state_sun_overflow) or 0
    return {
        toggle('sun', 'Ray-Traced Sun & Moon Shadows', 'Buildings, walls and hills cast real shadows from the sun and moon. '
            .. 'Off: the game\'s original lighting, and every lighting tab with it.', { part = GATE }),
        state(s == 'on' and ('Active: %s objects near you cast shadows (%s shapes built).'):format(c.v.state_sun_casters or '?', c.v.state_sun_shapes or '?')
            or s == 'waiting' and 'Paused this moment: ' .. (c.v.state_sun_why or '') .. '.'
            or s == 'unavailable' and 'Unavailable in the helper (code ' .. (c.v.state_sun_code or '?') .. ').'
            or s == 'starting' and 'Starting.' or nil),
        toggle('sun_cutouts', 'Foliage & Fence Shadows', 'Trees, bushes, grass, fences and grilles cast shadows too, through '
            .. 'the gaps between their leaves and bars.', { indent = 1, off = not on }),
        state(s == 'on' and c.on('sun_cutouts') and ('Of them %s trees, plants and fences%s.'):format(c.v.state_sun_cutouts or '?',
            over > 0 and (', %d farther ones left out (the limit)'):format(over) or '') or nil),
        slider('plant_self', 'Foliage Self-Shadowing', 0, 100, PCT, 100, 'How strongly a plant or fence shades itself. '
            .. '100%: every leaf shades the leaves behind it (half a bush in shade under a low sun). 0%: evenly lit, as the '
            .. 'game drew it; it still casts its shadow on everything else.',
            { indent = 2, off = not own or not c.on('sun_cutouts') }),
        toggle('sun_characters', 'Character Shadows', 'Players, NPCs and monsters are shaded by the shadows they stand in, '
            .. 'and those on screen cast their own.', { indent = 1, off = not on }),
        toggle('bodies_pixel', 'Per-Pixel Character Lighting', 'The sun and moon light characters at every pixel instead of '
            .. 'at the corners of their polygons, so light flows smoothly across faces, arms and gear.',
            { indent = 2, off = not on or not c.on('sun_characters') }),
        toggle('sun_own', 'Enhanced Sun & Moon Lighting', 'XIris lights the scenery from the sun or moon\'s real direction, '
            .. 'and a ray decides where its light reaches. Off: the game\'s sunlight with XIris shadows. Most lighting tabs '
            .. 'need it.', { indent = 1, off = not on, part = GATE }),
        state(c.v.state_sun_own == 'unavailable' and 'Unavailable (the game\'s sunlight meanwhile; xiris.log says why).' or nil),
        -- (with our own light on, Shadow Darkness sets the shade: the renderer holds the strength at 100 %)
        slider('sun_strength', 'Shadow Strength', 0, 100, PCT, 100, 'Only with Enhanced Sun & Moon Lighting off: how much '
            .. 'of the game\'s sunlight a shadow takes away. 100%: all of it. With it on, Shadow Darkness (Shadows & AO) '
            .. 'sets the shade.', { indent = 2, off = not on or c.on('sun_own') }),
        choice('sun_rock', 'Terrain Shading', { { 0, 'Smooth' }, { 1, 'Flat' } },
            'Low-poly rock and ground. Smooth keeps the game\'s rounded light where a face turns toward the light and fades '
            .. 'it over a few degrees where it turns away. Flat: an exact shadow line, but every face shows, like a cut gem.',
            { indent = 2, off = not own }),
        slider('rock_soft', 'Terrain Shadow Smoothing', 0, 100, PCT, 100, 'Where a rock turns from the light, Smooth cuts '
            .. 'the light face by face. Higher: the cut follows the rock\'s rounded shape, a soft fade across its faces.',
            { indent = 3, off = not own or c.num('sun_rock') ~= 0, part = 'Partly: only at the edge of light and shade' }),
        toggle('sun_layers', 'No Fake Sunlight Under Roofs', 'The game lays sunlit copies of stone over covered floors and '
            .. 'walls to suggest daylight coming in. On: a ray decides whether the sun really reaches them. Only while '
            .. 'Game\'s Daylight Layers (the Experimental tab) is on.',
            { indent = 1, off = not own or not c.on('sun_layers_drawn') }),
        toggle('sun_all', 'Sunlight in Covered Areas', 'Covered streets, rooms and the characters in them get sun or moon '
            .. 'light wherever a ray reaches them through an opening. Only where there is a real sun or moon, not in caves.',
            { indent = 1, off = not own }),
        slider('sun_tilt', 'Sun & Moon Path Tilt', 0, 45, '%.0f degrees', 1, 'The sun and moon cross the sky a little to '
            .. 'the south: south walls lit, north walls in shade, shadows lean. 0: straight overhead, as in the game.',
            { indent = 1, off = not own, step = 5 }),
        slider('night', 'Night Darkness', 0, 100, PCT, 100, 'Outdoors, nights get darker from dusk and lighter again by '
            .. 'morning, while lamps and torches keep their light. 0%: the game\'s nights.', { indent = 1, off = not own }),
        heading('Shadow Edges'),
        toggle('sun_soft', 'Soft Shadows', 'A shadow\'s edge is sharp near what casts it and softer the farther away it '
            .. 'is, as with real sunlight. Off: hard edges.', { indent = 1, off = not own }),
        slider('sun_size', 'Sun & Moon Size', 0.1, 2, '%.2f degrees', 1, 'How wide the sun and moon are in the sky, which '
            .. 'sets how soft shadow edges get. 0.53 is the real size.', { indent = 2, off = not own or not c.on('sun_soft'), step = 0.05 }),
        heading('Dawn & Dusk'),
        toggle('sun_horizon', 'Smooth Sunrise & Sunset', 'Sunlight fades out as the sun sets and moonlight fades in as the '
            .. 'moon rises, instead of switching at once at 06:00 and 18:00.', { indent = 1, off = not own }),
        slider('sun_horizon_height', 'Sunrise & Sunset Fade Angle', 2, 30, '%.0f degrees', 1, 'How high above the horizon '
            .. 'the fade starts. Higher: a longer, gentler dawn and dusk.', { indent = 2, off = not own or not c.on('sun_horizon'), step = 1 }),
        heading('Surfaces'),
        slider('material_maps', 'Material Maps', 0, 300, PCT, 100, 'Surface detail from a material pack (none is included): '
            .. 'stone, sand, wood and gear catch the sun, moon and lamps in their grain; with Path Tracing reflections, '
            .. 'smooth spots reflect more than rough ones. Needs the pack in the "materials" folder beside XIris. 0%: off.',
            { indent = 1, off = not own, step = 10 }),
        state(c.num('material_maps') > 0 and c.v.state_materials and c.v.state_materials ~= 'off'
            and 'Material maps: ' .. c.v.state_materials .. '.' or nil),
        state('Not shadowed yet: characters off screen, and indoor zones.'),
    }
end

local function bounce(c)
    local b, bl, ours = not c.on('sun_bounce'), not c.on('bounce_lamps'), c.on('bounce_ours')
    local probes = 'Partly: the light probes\' share only'
    local s = c.v.state_bounce or 'off'
    return {
        toggle('sun_bounce', 'Global Illumination (GI)', 'Light bounces off what it lands on and lights what is around it: a '
            .. 'sunlit wall brightens the shade opposite, light comes in through doorways, and the open sky lights only what '
            .. 'can see it. It replaces the game\'s flat light.', { part = GATE }),
        state(c.on('sun_bounce') and s ~= 'on' and s ~= 'off' and 'GI: ' .. s .. '.' or nil),
        slider('bounce_strength', 'GI Intensity', 0, 300, PCT, 100, 'How bright the bounced light is. 100%: as measured.', { indent = 1, off = b }),
        slider('bounce_sky', 'Skylight Intensity', 0, 300, PCT, 100, 'The light of the open sky, only where the sky can be '
            .. 'seen. 100% makes open ground about as bright as the game draws it.', { indent = 1, off = b }),
        slider('bounce_back', 'Secondary Bounces', 0, 100, PCT, 100, 'How much light carries on after its first bounce. 0%: '
            .. 'one bounce only, darker rooms and deep shade.', { indent = 1, off = b }),
        slider('bounce_colour', 'Color Bleeding', 0, 100, PCT, 100, 'How much bounced light takes the color of what it '
            .. 'bounced off (red brick gives reddish light). 0%: plain grey light.', { indent = 1, off = b, part = probes }),
        slider('bounce_speed', 'GI Response Speed', 5, 100, PCT, 100, 'How quickly bounced light follows a change (the sun '
            .. 'moving, a cloud). 100%: at once.', { indent = 1, off = b, part = probes }),
        toggle('bounce_lamps', 'Lamps & Torches in GI', 'Lamps and torches near you light the walls and floors the light '
            .. 'probes see, so their light spreads into covered streets and corners. The nearest 32 at a time.',
            { indent = 1, off = b, part = probes }),
        state(c.on('sun_bounce') and not bl and s == 'on' and ('%d lamps and torches near you light the probes.'):format(c.num('state_bounce_lamps')) or nil),
        slider('bounce_lamp_strength', 'Lamp GI Intensity', 0, 300, PCT, 100, 'How strong lamp and torch light is in the '
            .. 'probes. 100%: the game\'s own strength.', { indent = 2, off = b or bl, part = probes }),
        heading('Ambient Light'),
        toggle('bounce_ours', 'Ambient Light Through GI', 'The game\'s own ambient light is no longer painted on the scenery: '
            .. 'the light probes carry it, so it reaches into corners and changes smoothly through doorways. Path Tracing '
            .. 'needs it.', { off = b, part = GATE }),
        slider('min_light', 'Minimum Brightness', 0, 300, PCT, 100, 'If nights, caves or dungeons are too dark: no place gets '
            .. 'less light from all around than this share of the zone\'s ambient light. Sunlight and lamps are not touched. '
            .. '0%: XIris\'s light alone.', { indent = 1, off = b or not ours }),
        slider('bounce_fill', 'Indoor Ambient Fill', 0, 300, PCT, 100, 'How much of the game\'s ambient light closed-in '
            .. 'surfaces take. 100%: as the game gives it.', { indent = 1, off = b or not ours, part = probes }),
        -- (the renderer's older path, used only with Ambient Light Through GI off: look_effective)
        slider('bounce_floor', 'Minimum Light (Older Mode)', 0, 100, PCT, 100, 'Only with Ambient Light Through GI off: no '
            .. 'place gets less light than this share of the game\'s flat light, so dark corners stay readable. With it on, '
            .. 'Minimum Brightness does this.', { indent = 1, off = b or ours, part = probes }),
        toggle('bounce_caves', 'GI in Caves & Indoor Zones', 'Only with Ambient Light Through GI off (with it on, GI runs '
            .. 'everywhere): where a zone has no sun or moon, the probes hold lamp and torch light alone. Off: no GI there.',
            { indent = 1, off = b or ours }),
        heading('Characters'),
        slider('glow_light', 'Character Self-Glow', 0, 100, PCT, 100, 'Avatars, some trusts and monsters glow: the game keeps '
            .. 'them bright at night and in shade. This much of that glow stays theirs. 0%: lit like everyone else.'),
    }
end

local function shade(c)
    local ao = not c.on('ao')
    local traced_ao = 'Path Tracing shades corners itself'   -- (it keeps only Minimum Brightness's lift: nothing to see)
    return {
        slider('sun_darkness', 'Shadow Darkness', -100, 100, '%+.0f%%', 100, 'How dark the shade is on ground, rock, '
            .. 'buildings and plants: cast shadows and faces turned from the light. Above 0% darker, below lighter.', { step = 10 }),
        slider('sun_characters_shade', 'Character Shadow Darkness', 0, 100, '%.0f%% darker', 100, 'How dark players, NPCs and '
            .. 'monsters are where the sun doesn\'t reach them. The game keeps them about twice as bright as the ground '
            .. 'there; about 50% matches the ground.', { off = not c.on('sun_characters'), why = 'Path Tracing lights characters itself' }),
        slider('paint_shade', 'Baked Shading', 0, 100, PCT, 100, 'How much of the shade the game painted into the '
            .. 'scenery\'s corners stays under XIris\'s light, which shades corners itself. Lower takes that shade out and '
            .. 'keeps the color.'),
        { kind = 'button', label = 'Reset Shadow Darkness (0%, 0%)', help = 'Sets Shadow Darkness and Character Shadow '
            .. 'Darkness to 0%.', act = function(set)
            set('sun_darkness', '0.000'); set('sun_characters_shade', '0.000')
        end },
        heading('Ambient Occlusion'),
        toggle('ao', 'Ambient Occlusion (AO)', 'Spots with little open space around them (where a wall meets the floor, under '
            .. 'a ledge, at your feet) get less of the soft light from all around. Sunlight and lamp light are not touched; '
            .. 'plants and fences don\'t count.', { why = traced_ao }),
        slider('ao_strength', 'AO Intensity', 0, 100, PCT, 100, 'How much of that light a fully closed-in spot loses.',
            { indent = 1, off = ao, why = traced_ao }),
        slider('ao_radius', 'AO Radius', 0.25, 4, '%.2f units', 1, 'How far away something still counts as closing a spot '
            .. 'in. Small: thin lines in creases. Large: wide, soft shading.', { indent = 1, off = ao, why = traced_ao, step = 0.25 }),
        toggle('ao_bodies', 'Character AO', 'Characters are shaded the same way: under hats and arms, between the legs. '
            .. 'Needs Ray-Traced Local Lights and Local Lighting on Characters (Local Lights tab).',
            { indent = 1, off = ao or not c.on('lamps_own') or not c.on('lamps_marked'), why = 'Path Tracing shades them itself' }),
    }
end

local function lamps(c)
    local off = not c.on('lamps_own')
    return {
        toggle('lamps_own', 'Ray-Traced Local Lights', 'XIris works out each lamp\'s light at every point of the ground, '
            .. 'walls and buildings, and a ray decides whether the lamp reaches it: lamp shadows, and light that fades out '
            .. 'smoothly. Off: the game\'s lamp light, which shines through walls.', { part = GATE }),
        toggle('lamps_place', 'Light at the Visible Flame', 'The game hangs a lamp\'s light a unit or two below its flame. '
            .. 'On: a light that belongs to a lamp you can see shines from the flame itself.', { indent = 1, off = off }),
        toggle('lamps_add', 'Add Missing Lamp Lights', 'Many lamps and torches have no light in the game. On: each gets the '
            .. 'light of its nearest lit twin, from its own flame.', { indent = 1, off = off }),
        toggle('lamps_single', 'One Light per Lamp', 'A lamp that already has a game light within 4 units gets no second '
            .. 'one (castle torches stand in pairs).', { indent = 2, off = off or not c.on('lamps_add') }),
        toggle('lamps_body', 'Lanterns Glow From Within', 'A lantern\'s glass glows evenly with its own lamp\'s light, like a '
            .. 'bulb, whichever way it faces. Its bracket and everything around it keep ordinary light.', { indent = 1, off = off }),
        toggle('lamps_crystals', 'Crystals Give Light', 'Glowing crystals and Home Point crystals light what is around them: '
            .. 'a soft blue light of their own where the game gives them none. Off: they only glow.', { indent = 1, off = off }),
        toggle('lamps_windows', 'Window Lights', 'Lit windows that the game gives a light keep it. Off: those windows go '
            .. 'dark. XIris adds no light to other windows.', { indent = 1, off = off }),
        toggle('lamps_plants', 'Glowing Plant Lights', 'Glowing plants and mushrooms (Crawlers\' Nest, Carpenters\' Landing) '
            .. 'that the game gives a light keep it. Off: they only glow.', { indent = 1, off = off }),
        toggle('lamps_all', 'All Lamps in View', 'Every lamp and torch whose light comes within 300 units of you is lit (up '
            .. 'to 512), so a lamp far down a street already shines. Off: only the nearest 32.', { indent = 1, off = off }),
        toggle('lamps_indoors', 'Original Lighting in Indoor Zones', 'Only in zones with no sun or moon at all (a whole '
            .. 'dungeon underground or indoors): their fixed light is kept as the game draws it, with XIris\'s lamps. A cave in '
            .. 'an outdoor zone (Qufim Island\'s) is lit by the sun and moon and GI instead. Off: the fixed light is traced.',
            { indent = 1, off = off, part = 'On: no Path Tracing in those zones' }),
        slider('lamps_indoor_light', 'Original Indoor Brightness', 0, 100, PCT, 100, 'In zones with no sun or moon: how much '
            .. 'of the game\'s fixed light the ground and walls keep. 100% as the game draws it, 0% only XIris\'s lamps. '
            .. 'Characters always keep the game\'s light.',
            { indent = 2, off = off or not (c.on('lamps_indoors') or c.on('lamps_enclosed')) }),
        state(c.on('lamps_indoors') and c.v.state_zone_sky == '1' and 'The two above don\'t work here: this zone has a sun '
            .. 'and moon.' or nil),
        toggle('lamps_marked', 'Local Lighting on Characters & Foliage', 'Characters, trees and fences take XIris\'s lamp '
            .. 'light as the ground does, so someone in a lamp\'s shadow is not lit by it. Off: the game\'s lamp light on them.',
            { indent = 1, off = off }),
        slider('lamp_strength', 'Local Light Intensity', 0, 300, PCT, 100, '100%: the game\'s own strength.', { indent = 1, off = off }),
        slider('lamp_reach', 'Local Light Range', 100, 400, PCT, 100, 'How far a lamp\'s light carries. 100% fades out where '
            .. 'the game stops it; higher lets it thin out farther away, as real light does.', { indent = 1, off = off }),
        slider('lamp_size', 'Light Source Size', 0, 1, '%.2f units', 1, 'How wide a lamp is, which sets how soft its '
            .. 'shadows are. 0: a point of light, hard edges.', { indent = 1, off = off, step = 0.05 }),
        slider('lamps_far', 'Light Effect Draw Distance', 100, 500, PCT, 100, 'How far away the game keeps showing a lamp\'s '
            .. 'flame, glow and crystal, and the glass they hang in (Port Jeuno\'s wall lanterns go out at about 25 units, '
            .. 'the room in plain sight). 100%: the game\'s distances.', { step = 50 }),
        heading('Spells & Halos'),
        slider('spell_light', 'Spell & Ability Lighting', 0, 300, PCT, 100, 'Spells, job abilities, weapon skills and '
            .. 'monster moves light what is around them, with shadows, while they show. 0%: none.', { indent = 1, off = off, step = 25 }),
        slider('spell_reach', 'Spell Light Range', 3, 15, '%.1f units', 1, 'How far a spell\'s light carries.',
            { indent = 2, off = off or c.num('spell_light') == 0, step = 1 }),
        slider('halos', 'Light Halos', 0, 100, PCT, 100, 'A soft glow in the air around each lamp and torch, stronger in '
            .. 'ground mist.', { indent = 1, off = off }),
    }
end

local function traced(c)
    local off = not c.on('traced')
    local shine = c.num('traced_shine') > 0
    local s = c.v.state_traced
    local fsr, dlaa = upscaler_of(c)
    return {
        toggle('traced', 'Path Tracing', 'Every pixel sends rays each frame (sun or moon, lamps, sky, bounced light); Ray '
            .. 'Reconstruction (DLSS) or XIris\'s grain filter (FSR) removes the grain. The most demanding lighting. Needs '
            .. 'Enhanced Sun & Moon Lighting, GI, Ambient Light Through GI, Ray-Traced Local Lights and an upscaling mode.'),
        state(c.on('traced') and s and s ~= 'on' and s ~= 'off' and 'Not running: ' .. s .. '.' or nil),
        choice('traced_dlss', 'Path Tracing Upscaling Mode', { { 0, 'Same as Upscaling Tab' }, { 1, dlaa }, { 2, 'Quality' },
            { 3, 'Balanced' }, { 4, 'Performance' } }, 'The upscaling mode while path tracing runs; a mode here also lets it '
            .. 'run with the Upscaling tab Off. Removing the grain costs far more at full size: Quality is about twice as fast as '
            .. dlaa .. '.', { indent = 1, off = off, vr_why = 'In VR: the VR tab\'s upscaling mode' }),
        choice('traced_bounces', 'Light Bounces', { { 1, '1 (Least Grain)' }, { 2, '2 Bounces' }, { 3, '3 Bounces' } },
            'How many bounces are traced ray by ray before the light probes take over. More: finer bounced light, more '
            .. 'grain and cost. Leaves, grass and fences use the probes alone, so they stay steady as you move.',
            { indent = 1, off = off }),
        slider('traced_characters', 'Character Brightness', 50, 300, PCT, 100, 'How much of the traced light characters '
            .. 'take. 130% keeps them as bright as without path tracing.', { indent = 1, off = off }),
        choice('traced_lamps', 'Local Light Sampling', { { 0, 'Every Lamp in Range' }, { 1, '1 per Pixel' },
            { 2, '2 per Pixel' } }, 'Per pixel: each pixel traces one or two lamps, picked by how much light they would '
            .. 'give, so the cost no longer grows with the number of lamps.', { indent = 1, off = off }),
        choice('traced_preset', 'Ray Reconstruction Model', { { 0, 'NVIDIA Default' }, { 1, 'Preset D' }, { 2, 'Preset E' },
            { 3, 'Preset F' } }, 'Which NVIDIA Ray Reconstruction model removes the grain (DLSS only). A change takes a moment.',
            { indent = 1, off = off or fsr }),
        toggle('traced_regen', 'AMD Ray Regeneration', 'With FSR: AMD\'s own grain remover in place of XIris\'s, on Radeon '
            .. 'RX 9000 cards and newer (Windows 11). Not yet tested on such a card.', { indent = 1, off = off or not fsr }),
        state(c.on('traced') and fsr and c.on('traced_regen') and c.v.state_regen == 'unavailable'
            and 'AMD Ray Regeneration does not run here: XIris\'s grain filter instead.' or nil),
        heading('Sky'),
        slider('traced_sky', 'Directional Skylight', 0, 100, PCT, 100, 'The sky lights by direction: toward the horizon in '
            .. 'the color of the game\'s haze. 0%: one color for the whole sky.', { indent = 1, off = off }),
        toggle('traced_dome', 'Use the Game\'s Sky Colors', 'The sky\'s light takes the colors of the sky the game draws, '
            .. 'for the hour and the weather.', { indent = 2, off = off or c.num('traced_sky') == 0 }),
        heading('Reflections'),
        slider('traced_shine', 'Reflection Strength', 0, 100, PCT, 100, 'The scenery reflects what is around it. 0%: matte, '
            .. 'as the game draws it.', { indent = 1, off = off }),
        slider('traced_rough', 'Surface Roughness', 5, 100, PCT, 100, 'How blurred reflections are: 5% a mirror, 100% matte.',
            { indent = 2, off = off or not shine }),
        toggle('traced_surfaces', 'Reflections by Surface', 'Floors take the full strength, walls a quarter, grass and moss '
            .. 'none, and dark surfaces more than pale ones. Off: every surface alike.', { indent = 2, off = off or not shine }),
        slider('traced_water', 'Water Reflections', 0, 100, PCT, 100, 'Water reflects the sky, the shore and buildings, more '
            .. 'the flatter you look across it. So far only in zones built with water planes (Bastok Markets).', { indent = 1, off = off }),
        toggle('traced_screen', 'Detailed Characters in Reflections', 'Reflections show characters with their own textures '
            .. 'and gear, and lantern flares and spell glows. Off: a character as a figure in one color.',
            { indent = 2, off = off or (not shine and c.num('traced_water') == 0) }),
    }
end

local function effects(c)
    return {
        toggle('shafts', 'Volumetric Lighting', 'The air glows where the sun or moon reaches it and stays dark behind what '
            .. 'blocks it: light shafts through trees, arches and gaps. Not in caves or rooms with fixed light.'),
        slider('shaft_strength', 'Volumetric Intensity', 0, 200, PCT, 100, 'How much the lit air glows.', { indent = 1, off = not c.on('shafts'), step = 10 }),
        slider('mist', 'Ground Mist', 0, 100, PCT, 100, 'Low-lying mist in the zone\'s own fog color, thicker below you and '
            .. 'brighter toward the sun. 0%: none.'),
        slider('air_fog', 'Weather-Based Fog', 0, 100, PCT, 100, 'How thick the air is for Volumetric Lighting and Ground '
            .. 'Mist: at 100% it follows the game\'s fog (thick on a foggy day). 0%: the same air everywhere.'),
        slider('streaks', 'God Rays', 0, 100, PCT, 100, 'The bright sky near the sun streaks out past roof edges and through '
            .. 'branches. Only with the sun in front of you (a screen effect, apart from Volumetric Lighting).'),
        choice('glows', 'Distant Glows', { { 0, 'Hidden' }, { 1, 'Shown' } }, 'The orange light the game draws around far '
            .. 'houses and towers (Jeuno\'s residential area): big flat cards turned to the screen, so each swings through '
            .. 'the buildings as you turn the camera. Hidden: not drawn. Small glows (flames, sparks, spells) never change.'),
        toggle('glows_still', 'Stabilize Distant Glows', 'Each big card faces your character instead, at the lean it has '
            .. 'from the usual camera height, so its light holds still. Off: as the game draws them.',
            { indent = 1, off = c.num('glows') == 0, vr_why = 'Not in VR: each eye turns them to itself' }),
        toggle('lamp_halos', 'Lamp Glow Cards', 'The game\'s flat orange glow around lamps and torches: a card turned to '
            .. 'face the camera, so it swings as you turn. Off: only the lamp\'s own light and flame. Needs Ray-Traced Local '
            .. 'Lights (without them, the cards are all the light a lamp has).', { off = not c.on('lamps_own') }),
        toggle('gear_shine', 'PS2-Style Gear Shine', 'Reflective gear (plate, helmets) shines as the PS2 drew it. Off: the '
            .. 'PC game\'s own, which adds half.', { part = 'Partly: only in reflections' }),
        heading('Cel Shading'),
        toggle('cel', 'Cel Shading (Toon)', 'A drawn look: inked outlines and light painted in flat tones. Off: none of '
            .. 'it, whatever the settings below. Menus and names are not affected.', { vr_why = CEL_VR }),
        slider('cel_outline', 'Outline Strength', 0, 100, PCT, 100, 'Inked lines around characters, buildings and scenery. '
            .. '100%: bold black lines. Lower: finer, lighter lines. 0%: no outlines.', { vr_why = CEL_VR, off = not c.on('cel') }),
        slider('cel_width', 'Outline Width', 0.5, 4, '%.1f', 1, 'How thick the lines are at 100%. They grow with the '
            .. 'window, so a width looks the same at 1080p and 4K. Characters keep the full width; folds in the ground '
            .. 'and far shapes get finer lines.', { vr_why = CEL_VR, off = not c.on('cel') or not c.on('cel_outline'), step = 0.25 }),
        slider('cel_detail', 'Detail Lines', 0, 100, PCT, 100, 'Finer lines where a surface folds: ledges, door '
            .. 'frames, armour plates, crests in the ground. 0%: outer shapes only.',
            { vr_why = CEL_VR, off = not c.on('cel') or not c.on('cel_outline') }),
        slider('cel_fade', 'Line Distance', 0, 200, '%.0f', 1, 'Beyond this distance lines thin out, so far trees '
            .. 'and crowds are not covered in them. Lower: they thin out nearer. 200: never.',
            { vr_why = CEL_VR, off = not c.on('cel') or not c.on('cel_outline'), step = 5 }),
        slider('cel_shade', 'Flat Shading', 0, 100, PCT, 100, 'Light and shade painted in a few flat tones, like a cel. '
            .. 'Textures and the sky are not affected. 0%: the normal shading.', { vr_why = CEL_VR, off = not c.on('cel') }),
        slider('cel_tones', 'Shading Tones', 2, 8, '%.0f', 1, 'How many tones from dark to light. Fewer: flatter and '
            .. 'bolder. More: closer to the normal picture.', { vr_why = CEL_VR, off = not c.on('cel') or not c.on('cel_shade'), step = 1 }),
    }
end

-- Every check view the renderer has (its `view` words), one at a time, in groups: a fourth field starts a group.
M.VIEWS = { { 0, 'Normal', 'off' },
    { 5, 'Shadow Check', 'sun', 'Sun & Moon' }, { 6, 'Sun & Moon Only', 'sunonly' }, { 7, 'Without Sun & Moon', 'nosun' },
    { 8, 'GI Only', 'bounce', 'Global Illumination' }, { 9, 'GI Light Probes', 'meters' }, { 10, 'Probe\'s-Eye View', 'rays' },
    { 11, 'Where No Sky Is Seen', 'closed' }, { 12, 'Path-Traced Reference', 'truth' },
    { 1, 'Motion Vectors', 'motion', 'Motion & Depth' }, { 2, 'Motion Error', 'error' }, { 4, 'Moving Objects', 'kind' },
    { 3, 'Depth', 'depth' }, { 13, 'Generated Frames Only', 'between', 'Frame Generation' } }
-- What each view shows, by its colors: the line under the list while it is chosen.
M.VIEW_KEYS = {
    [5] = 'Shadow Check: green lit, red in shadow (lighter where partly). Faces turned from the light: yellow ray clear, orange '
        .. 'blocked within 2 units, magenta 2 to 20, purple farther. Cyan and dark blue: trees, fences and characters, lit and '
        .. 'in shadow. Grey-violet: XIris\'s scenery with no sun share. Dimmed picture: pixels the sun pass skipped.',
    [6] = 'Sun & Moon Only: the sun or moon light alone; black where it does not reach (shadows, caves, covered places).',
    [7] = 'Without Sun & Moon: everything but the sun or moon light (GI, lamps, sky).',
    [8] = 'GI Only: the light probes\' light alone on the scenery, as on a white surface.',
    [9] = 'GI Light Probes: each probe as a dot in its own light; dark red: a probe holding none.',
    [10] = 'Probe\'s-Eye View: the world as a probe\'s rays see it, each surface in its flat bounce color, lit as its spots '
        .. 'are; violet: a surface met from behind.',
    [11] = 'Where No Sky Is Seen: violet where XIris counts a place as covered (its light probes see little or no open sky), '
        .. 'deeper the more closed in. There Indoor Ambient Fill adds the game\'s own light.',
    [12] = 'Path-Traced Reference: traced all the way from every pixel; hold the camera still and it clears up.',
    [1] = 'Motion Vectors: the color is the way each pixel moved, its strength how far (full at 24 pixels a frame); grey: still.',
    [2] = 'Motion Error: red where a pixel differs from where its motion says it came from (what smears or ghosts).',
    [4] = 'Moving Objects: what moved each pixel. Grey the camera only, orange characters, cyan moving scenery, green wind.',
    [3] = 'Depth: white near, black far; dark blue: the sky.',
    [13] = 'Generated Frames Only: only frame generation\'s made frames, each halfway between two real ones.',
}
local function checks(c)
    local on, off = c.v.check_on or '', c.v.check_off or ''
    return {
        state('For comparing: not saved, back to normal at every start. Each check turns on what it needs while it shows '
            .. '(your settings are kept), and puts it back when it is off.'),
        state(on ~= '' and 'Turned on while it shows: ' .. on .. '.' or nil),
        state(off ~= '' and 'Turned off while it shows: ' .. off .. '.' or nil),
        { kind = 'button', label = 'Turn All Diagnostics Off', help = 'Every view, overlay and comparison on this tab back to '
            .. 'normal, the held hour and the sped-up day too.', act = function(set, send)
            send('view off')   -- (the Path Tracing View and AO Only with it: one view at a time)
            for _, k in ipairs({ 'lamps_balls', 'material_check', 'sun_stage', 'sun_run' }) do if c.on(k) then set(k, 0) end end
            for _, k in ipairs({ 'sun_tuning', 'scenery_paint', 'characters_ambient' }) do if c.num(k) == 0 then set(k, 1) end end
        end },
        { kind = 'view', key = 'view', label = 'Lighting View', items = M.VIEWS, help = 'In place of the picture: one view of '
            .. 'how XIris draws it. One view at a time: choosing one here, a Path Tracing View or AO Only sets the others back '
            .. 'to normal. The line below says what the chosen one shows. Path tracing pauses under every view but GI Only.',
            check = true, vr_note = 'In VR, Path-Traced Reference, Motion Error and Generated Frames Only are not drawn' },
        state(M.VIEW_KEYS[c.num('view')]),
        choice('traced_view', 'Path Tracing View', { { 0, 'Normal Picture' }, { 1, 'Direct Light' }, { 2, 'Indirect Light' },
            { 3, 'Minimum Brightness Share' }, { 4, 'Probe Light per Pixel' }, { 5, 'Albedo (Surface Color)' },
            { 6, 'Surface Normals' } }, 'One part of the path-traced light alone. Turns on Path Tracing, and what it needs, '
            .. 'while it shows.', { check = true }),
        toggle('ao_view', 'AO Only', 'Ambient occlusion by itself on white, to see where it falls. Path tracing (which '
            .. 'shades corners itself) is off while it shows.', { check = true }),
        toggle('lamps_balls', 'Show Light Sources', 'Every lamp light near you as a ball of its color, where its light comes '
            .. 'from, through walls too. Dark rim: the game\'s light; white rim: moved to the visible flame; green rim: added by XIris.',
            { check = true }),
        toggle('material_check', 'Material Map Coverage', 'Green over scenery whose texture has material maps, red where the '
            .. 'pack has none for it (an HD pack\'s texture without a names file, or one the pack never had). Works with '
            .. 'Material Maps at 0% too.', { check = true }),
        heading('Time of Day'),
        toggle('sun_stage', 'Hold Sun & Moon at an Hour', 'The sun and moon, the light\'s color, the fog, the sky and the '
            .. 'lamps that light at night as at the hour below, whatever the game\'s clock says. NPCs and everything else keep '
            .. 'the game\'s time.',
            { check = true }),
        slider('sun_hour', 'Hour', 0, 24, '%.2f h', 1, 'The hour held, or the one a running day starts from: 0 to 24 (18.5 is '
            .. '18:30). Dawn is near 6, dusk near 18.',
            { indent = 1, off = not (c.on('sun_stage') or c.on('sun_run')), step = 0.25, check = true }),
        toggle('sun_run', 'Speed Up the Day', 'From the hour above, the sun and moon, the light\'s color, the fog, the '
            .. 'sky and the lamps that light at night go through a whole day in the minutes below, round and round until turned off. For filming; the '
            .. 'game\'s clock is untouched.', { check = true }),
        slider('sun_day_minutes', 'Minutes for a Whole Day', 0.25, 10, '%.2f min', 1, 'How many real minutes a whole day '
            .. 'takes: 1 is a day each minute. Can be changed while it runs. (The game\'s own day is 57.6 minutes.)',
            { indent = 1, off = not c.on('sun_run'), step = 0.25, check = true }),
        state(c.v.state_sun_stage and c.v.state_sun_stage:find('^unavailable') and 'Unavailable ' .. c.v.state_sun_stage:sub(13) .. '.' or nil),
        heading('Compare Lighting'),
        toggle('sun_tuning', 'Apply My Shadow Darkness', 'Off shows Shadow Darkness and Character Shadow Darkness at 0% for '
            .. 'comparing; your values are kept.', { check = true }),
        toggle('scenery_paint', 'Show Baked Shading', 'Off: the shade painted into the scenery\'s corners is taken out '
            .. 'entirely.', { check = true }),
        toggle('characters_ambient', 'Character Ambient Light', 'Off: characters get no ambient light, only the sun or moon '
            .. 'and lamps.', { why = 'Path-traced characters take none', check = true }),
    }
end

-- The headset: its picture (the look's settings) and its own placement and camera (M.HEADSET: the renderer's VR settings).
-- Greyed outside the headset.
local function vr(c)
    local function h(o) o = o or {}; o.headset = true; return o end
    return {
        heading('Image Quality'),
        { kind = 'modes', key = 'vr_dlss', label = c.v.state_upscaler == 'fsr' and 'VR FSR / Native AA' or 'VR DLSS / DLAA',
            off = select(3, upscaler_of(c)), dlaa = select(2, upscaler_of(c)),
            help = 'The headset\'s own upscaling mode (the Upscaling tab\'s upscaler), apart from the desktop one.' },
        slider('vr_edge', 'Lens Edge Optimization', 0, 60, '%.0f degrees', 1, 'Beyond this angle from the middle of each '
            .. 'lens, where the lens blurs the picture anyway, shadows, lamp light and AO are worked out for one pixel in '
            .. 'four, and Volumetric Lighting takes half its steps: faster. 0: every pixel in full.', { step = 5 }),
        toggle('vr_spacewarp', 'Spacewarp', 'A new picture at every headset refresh, also between the game\'s frames: the '
            .. 'last one moved to where your head is and the world carried along its own motion, so turning, walking and '
            .. 'moving characters glide.'),
        slider('headset_scale', 'VR Render Scale', 25, 150, PCT, 100, 'The headset\'s image resolution compared with '
            .. 'SteamVR\'s recommended size. Applied when the headset program restarts (the button below).', h({ step = 5 })),
        { kind = 'button', label = 'Restart Headset Program', help = 'Applies VR Render Scale: the headset goes black for a '
            .. 'moment, the game keeps running.', headset = true, indent = 1, act = function(set) set('headset_restart', 1) end },
        heading('Menu Panel'),
        slider('headset_ui_dist', 'Menu Distance', 0.5, 5, '%.2f m', 1, 'How far in front of you the game\'s menus hang.', h({ indent = 1, step = 0.25 })),
        slider('headset_ui_size', 'Menu Size', 20, 140, '%.0f degrees', 1, 'How wide the menus are, as an angle of your view.', h({ indent = 1, step = 5 })),
        slider('headset_ui_down', 'Menu Vertical Offset', -60, 60, '%.0f degrees', 1, 'How far below straight ahead the menus hang '
            .. '(below 0: above it).', h({ indent = 1, step = 5 })),
        slider('headset_menu_width', 'Menu Resolution Width', 640, 7680, '%.0f pixels', 1, 'The game\'s menu resolution, from '
            .. 'the next game start (when your launch profile takes it).', h({ indent = 1, step = 160 })),
        slider('headset_menu_height', 'Menu Resolution Height', 480, 4320, '%.0f pixels', 1, 'As the width: from the next game start.', h({ indent = 1, step = 90 })),
        heading('Names & Target'),
        slider('headset_labelscale', 'Nameplate Size', 0.25, 3, '%.2f x', 1, 'The names over characters.', h({ indent = 1, step = 0.25 })),
        slider('headset_cursorscale', 'Target Cursor Size', 0.25, 3, '%.2f x', 1, 'The arrow over your target.', h({ indent = 1, step = 0.25 })),
        heading('Camera & Comfort'),
        toggle('headset_level', 'Keep Horizon Level', 'The game\'s camera no longer tips up and down: the horizon stays level.', h()),
        toggle('headset_follow', 'Camera Follows Head', 'The game turns its camera with your head, so it also draws what you '
            .. 'turn toward.', h()),
        { kind = 'button', label = 'Recenter View', help = 'Straight ahead becomes the way you face now (also /xiris recenter).', headset = true,
            act = function(set) set('headset_recenter', 1) end },
    }
end

-- Settings still being tried: they change how XIris draws, and are kept between starts.
local function experimental(c)
    return {
        toggle('sun_layers_drawn', "Game's Daylight Layers", 'The game lays see-through sunlit copies over some stone '
            .. "to fake daylight. Over XIris's own light they show as seams, bright patches and pale decals. Off (at "
            .. "first start): not drawn, so XIris's own light alone lights the stone under them. On: drawn, as before."),
    }
end

local BUILD = { display = display, dlss = dlss, sun = sun, bounce = bounce, shade = shade, lamps = lamps, traced = traced,
    effects = effects, experimental = experimental, checks = checks, vr = vr }
-- Tabs whose rows all need our own sun and moon light (the lighting): greyed, with a line saying so, while it is off.
-- (Not the diagnostics: a view left on must always be switchable back.)
local NEEDS_OWN = { bounce = true, shade = true, lamps = true, traced = true, effects = true, experimental = true }

-- The rows of a tab, from the renderer's values `v`: each with `off` (greyed) and `note` (a line beside it) worked out.
function M.rows(tab, v)
    local function num(k) return tonumber(v[k]) or 0 end
    local c = { v = v, num = num, vr = v.state_vr == '1', pt = v.state_traced == 'on' }
    c.on = function(k) return num(k) ~= 0 end
    local list, rows = BUILD[tab](c), {}
    local lit = c.on('sun') and c.on('sun_own')
    local no_rt = v.state_rt == 'no' and tab ~= 'display' and tab ~= 'dlss' and tab ~= 'vr'
    local away = tab == 'vr' and not c.vr   -- (the VR tab outside the headset: shown, greyed)
    if no_rt then list[0] = state('Ray tracing is unavailable: ' .. (v.state_rt_why or '?') .. '. The game\'s original lighting is used.')
    elseif NEEDS_OWN[tab] and not lit then list[0] = state('Needs Ray-Traced Sun & Moon Shadows and Enhanced Sun & Moon Lighting (the Sun & Moon tab).')
    elseif away then list[0] = state('VR only: start XIris VR to use these.') end
    for i = 0, table.maxn(list) do
        local r = list[i]
        if r then
            r.indent = r.indent or 0
            -- (in the headset: what it turns off greyed, with why on its line; the headset's own settings need the renderer's)
            r.off = r.off or no_rt or (NEEDS_OWN[tab] and not lit) or (c.pt and r.why ~= nil) or away or
                (r.headset == true and v.headset_ready ~= '1') or (c.vr and r.vr_why ~= nil) or false
            if c.vr and r.vr_why then r.note = r.vr_why
            elseif c.pt and r.why then r.note = r.why elseif c.pt and r.part then r.note = r.part end
            if c.vr and r.vr_note then r.note = r.vr_note end
            rows[#rows + 1] = r
        end
    end
    return rows
end
M.REMEMBER = {}
for _, k in ipairs(M.ORDER) do M.REMEMBER[k] = true end
return M
