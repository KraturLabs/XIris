addon.name    = 'xiris';
addon.author  = 'KraturLabs';
addon.version = '0.2';
addon.desc    = 'Graphics settings for XIris: /xiris opens the panel';
-- The settings panel: tabs of every setting the renderer takes while it runs (xiris_rows.lua, shared with the Windower
-- panel), each greyed where it cannot act now (what it needs is off, or path tracing does it its own way), and never a
-- word in the chat. What is changed is remembered per character, in Ashita's config\addons\xiris\characters\<name>.txt,
-- and sent again when that character logs in (a character with no file of their own starts from settings.txt beside it,
-- where the panel saved for everyone before); everything else is the renderer's own start values. Each game keeps its own
-- settings, so several games at once (multiboxing) never change each other's. Copy From takes another character's saved
-- settings. Reset to Defaults puts every setting back to the start values (the renderer's "defaults"), a right-click one
-- setting (from the start values the renderer lists: default_<key>). /xiris opens and closes it; /xiris <tab> opens it on a tab.
require('common');
local ffi = require('ffi');
local imgui = require('imgui');
local R = require('xiris_rows');
ffi.cdef[[
void* __stdcall GetModuleHandleA(const char*);
void* __stdcall GetProcAddress(void*, const char*);
unsigned long long __stdcall GetTickCount64(void);
int __stdcall QueryPerformanceCounter(int64_t*);
int __stdcall QueryPerformanceFrequency(int64_t*);
typedef struct {
    float ui_dist, ui_size, ui_down, labelscale, cursorscale, level, follow, scale, menu_width, menu_height;
    unsigned revision, recenter, restart;
} XI12_VR_SETTINGS;
]];
local kernel = ffi.load('kernel32');
local send, getvalues;
local vrsend, vrget;   -- the headset's own settings (the VR tab: R.HEADSET), where the renderer has them
local vr_settings = ffi.new('XI12_VR_SETTINGS[1]');
local buffer = ffi.new('char[16384]');
local open, select_tab = { false }, nil;
local values, values_at = {}, -1e9;
local saved, imported, applied, next_try, save_failed = {}, false, false, 0, false;
local character, copy_from, others_list, others_at, next_who = nil, nil, {}, -1e9, 0;   -- (the character logged in, nil before)
local DLSS_NAMES = { 'Off', 'DLAA', 'Quality', 'Balanced', 'Performance' };
local function now_ms() return tonumber(kernel.GetTickCount64()); end

local function connect()
    if send then return true; end
    if xiris_fake then   -- the offline test's stand-in
        send, getvalues, vrsend, vrget = xiris_fake.send, xiris_fake.values, xiris_fake.vr_send, xiris_fake.vr_get;
        return true;
    end
    local module = kernel.GetModuleHandleA('d3d8.dll');
    if module == nil then return false; end
    local function symbol(name, signature)
        local p = kernel.GetProcAddress(module, name);
        if p == nil then p = kernel.GetProcAddress(module, '_' .. name); end
        if p ~= nil then return ffi.cast(signature, p); end
    end
    local s, g = symbol('xi12_look_command', 'int (__cdecl *)(const char*)'), symbol('xi12_look_values', 'unsigned (__cdecl *)(char*, unsigned)');
    if s and g then send, getvalues = s, g; end
    vrsend = symbol('xi12_vr_command', 'int (__cdecl *)(const char*)');
    vrget = symbol('xi12_vr_settings', 'int (__cdecl *)(XI12_VR_SETTINGS*, unsigned)');
    return send ~= nil;
end
local function read_values()
    getvalues(buffer, 16384);
    local v = {};
    for k, val in ffi.string(buffer):gmatch('([%w_]+)=([^\n]*)') do v[k] = val; end
    for k in pairs(R.LOCAL) do v[k] = saved[k] or '0'; end   -- (the panel's own, beside the renderer's)
    -- (the headset's own settings, from the renderer's VR settings: only while it has them, VR configured)
    if vrget and vrget(vr_settings, ffi.sizeof('XI12_VR_SETTINGS')) ~= 0 then
        v.headset_ready = '1';
        for key, h in pairs(R.HEADSET) do v[key] = tostring(tonumber(vr_settings[0][h[1]])); end
    end
    values, values_at = v, now_ms();
    return v.ready == '1';
end
local function num(key) return tonumber(values[key]) or 0; end

local function config(name) return AshitaCore and ('%s\\config\\addons\\%s'):format(AshitaCore:GetInstallPath(), name); end
local function read_into(path, into)
    local f = path and io.open(path, 'r');
    if not f then return false; end
    for line in f:lines() do
        local k, v = line:match('^([%w_]+)=(%S+)');
        if k == 'imported' then imported = true;
        elseif k and R.REMEMBER[k] and tonumber(v) then into[k] = v; end
    end
    f:close();
    return true;
end
local function character_file(name) return config('xiris\\characters\\' .. name .. '.txt'); end
local function write_saved()
    if not character then return; end   -- (before login: in use, not saved)
    local path = character_file(character);
    if not path then return; end
    local folder = path:match('^(.*)\\');
    if ashita.fs and not ashita.fs.exists(folder) then ashita.fs.create_dir(folder); end
    local f = io.open(path, 'w');
    save_failed = f == nil;   -- said in the panel, not the chat
    if not f then return; end
    for _, k in ipairs(R.ORDER) do if saved[k] then f:write(k, '=', saved[k], '\n'); end end
    if imported then f:write('imported=1\n'); end
    f:close();
end
-- The character's saved settings. One with no file of their own starts from settings.txt, where the panel saved for every
-- character before, and the retired developer add-on's settings come over once (it was loaded after this one, so its won).
local function load_saved(name)
    saved, imported = {}, false;
    if read_into(character_file(name), saved) then return; end
    read_into(config('xiris\\settings.txt'), saved);
    if not imported and read_into(config('xirisdev\\options.txt'), saved) then imported = true; end
    if next(saved) or imported then write_saved(); end
end
-- The headset's own settings: through the renderer's VR channel, which keeps them itself (its vr-settings.ini, 'save').
local function vr(line) return vrsend ~= nil and vrsend(line) ~= 0; end
-- A change: sent at once; remembered unless it is a check or a slider still being dragged (remembered when let go).
local function set(key, value, remember)
    local text = type(value) == 'boolean' and (value and '1' or '0') or tostring(value);
    if R.LOCAL[key] then values[key], saved[key] = text, text; write_saved(); return; end
    if R.HEADSET_ACTIONS[key] then for _, line in ipairs(R.HEADSET_ACTIONS[key]) do vr(line); end return; end
    if R.HEADSET[key] then
        if vr(R.headset_line(key, text)) then values[key] = text; end
        if remember ~= false then vr('save'); end
        return;
    end
    if send(R.COMMANDS[key](text)) ~= 0 then values[key] = text; end
    if key == 'preset' then R.after_preset(saved, values); end
    if remember ~= false and R.REMEMBER[key] then saved[key] = text; write_saved(); end
end
local function remember(key)
    if R.HEADSET[key] then vr('save'); return; end   -- (a headset slider let go: the renderer saves it)
    if R.REMEMBER[key] and values[key] then saved[key] = values[key]; write_saved(); end
end
-- A pick in a list or of a mode: sent when it changes the value; the value in use is only remembered (sending a DLSS
-- mode again would make DLSS anew).
local function pick(key, value) if num(key) ~= value then set(key, value) else remember(key) end end
-- One setting back to its start value (a right-click), and no longer saved. The renderer lists the start value of each
-- setting that has moved (default_<key>); the headset's own settings are left as they are.
local function to_default(key)
    if R.HEADSET[key] or R.HEADSET_ACTIONS[key] then return; end
    local d = R.LOCAL[key] and '0' or values['default_' .. key];
    if d and d ~= values[key] then set(key, d); end
    if saved[key] then saved[key] = nil; write_saved(); end
end
-- Every setting back to its start value (Reset to Defaults), and nothing saved; the headset's own settings are kept.
local function reset_all()
    send('defaults');
    saved = {};
    write_saved();
    values_at = -1e9;   -- (read again at once)
end
-- The character logged in (nil on the title screen and the character list), looked for twice a second. When it changes
-- to another, every setting goes back to its start value before theirs are sent.
local function player_name()
    local memory = AshitaCore and AshitaCore.GetMemoryManager and AshitaCore:GetMemoryManager();
    if not memory or memory:GetPlayer():GetLoginStatus() ~= 2 then return nil; end
    local name = memory:GetParty():GetMemberName(0);
    return name ~= nil and name ~= '' and name or nil;
end
local function follow_character()
    if now_ms() < next_who then return; end
    next_who = now_ms() + 500;
    local name = player_name();
    if not name or name == character then return; end
    if character and connect() then send('defaults'); values_at = -1e9; end
    character, copy_from, others_at = name, nil, -1e9;
    load_saved(name);
    applied, next_try = false, 0;
end
-- Copy From: the other characters with saved settings on this PC (looked at every 2 s while the panel is open), and theirs
-- taken in place of this character's, at once and from then on.
local function others()
    if now_ms() - others_at < 2000 then return others_list; end
    others_at, others_list = now_ms(), {};
    local folder = config('xiris\\characters\\');
    for _, file in ipairs(folder and ashita.fs.get_dir and ashita.fs.get_dir(folder, '.*\\.txt', false) or {}) do
        local name = file:match('([^\\]+)%.txt$');
        if name and name ~= character then others_list[#others_list + 1] = name; end
    end
    table.sort(others_list);
    return others_list;
end
local function copy_settings(name)
    local s = {};
    if not read_into(character_file(name), s) then return; end
    saved = s;
    write_saved();
    send('defaults');
    applied, next_try, values_at = false, 0, -1e9;
end
local function copy_row()
    if not character then return; end
    imgui.TextDisabled(('Settings for %s.'):format(character));
    local list = others();
    if #list == 0 then return; end
    local known = false;
    for _, n in ipairs(list) do known = known or n == copy_from; end
    if not known then copy_from = list[1]; end
    imgui.SameLine();
    if imgui.BeginCombo('Copy From##xiris_copy', copy_from, 0) then
        for _, n in ipairs(list) do if imgui.Selectable(n, n == copy_from) then copy_from = n; end end
        imgui.EndCombo();
    end
    imgui.ShowHelp('Another character\'s saved settings: the characters that changed a setting in XIris on this PC.');
    imgui.SameLine();
    if imgui.Button('Copy##xiris_copy') then imgui.OpenPopup('##xiris_copy'); end
    imgui.ShowHelp(('Replaces %s\'s settings with the chosen character\'s, at once and at every login. The VR tab\'s headset placement settings are kept.'):format(character));
    if imgui.BeginPopup('##xiris_copy') then
        imgui.TextUnformatted(('Replace %s\'s settings with %s\'s?'):format(character, copy_from));
        if imgui.Button('Copy Settings##xiris_copy') then copy_settings(copy_from); imgui.CloseCurrentPopup(); end
        imgui.SameLine();
        if imgui.Button('Cancel##xiris_copy') then imgui.CloseCurrentPopup(); end
        imgui.EndPopup();
    end
end
local function right_clicked(r) return not r.off and imgui.IsItemClicked(ImGuiMouseButton_Right or 1); end
-- Once the character is known and the renderer is ready: what they changed before, once.
local function apply_saved()
    if applied or not character or now_ms() < next_try then return; end
    next_try = now_ms() + 500;
    if not connect() or not read_values() then return; end
    for _, k in ipairs(R.ORDER) do if saved[k] and not R.LOCAL[k] then send(R.COMMANDS[k](saved[k])); end end
    applied = true;
end

-- The FPS counter (/xiris fps): the game's frames, counted over each half second (FPS), and under it what
-- reaches the eye beside them, as the renderer counts it: frame generation's frames (FG) or the headset's moved pictures
-- (SW, spacewarp).
local qpc, qpf = ffi.new('int64_t[1]'), ffi.new('int64_t[1]');
kernel.QueryPerformanceFrequency(qpf);
local fps_open, fps_frames, fps_since, fps_text = { true }, 0, nil, nil;
local FPS_FLAGS = bit.bor(ImGuiWindowFlags_NoTitleBar or 0, ImGuiWindowFlags_NoResize or 0, ImGuiWindowFlags_NoScrollbar or 0,
    ImGuiWindowFlags_NoCollapse or 0, ImGuiWindowFlags_AlwaysAutoResize or 0, ImGuiWindowFlags_NoFocusOnAppearing or 0,
    ImGuiWindowFlags_NoNav or 0);
local function frame_rate()
    kernel.QueryPerformanceCounter(qpc);
    local t = tonumber(qpc[0]) / tonumber(qpf[0]);
    if not fps_since then fps_since, fps_frames = t, 0; end
    fps_frames = fps_frames + 1;
    if t - fps_since >= 0.5 then
        fps_text = ('FPS %.0f'):format(fps_frames / (t - fps_since));
        if saved.show_fps == '1' and connect() then
            read_values();
            local kind, shown = values.state_shown, tonumber(values.state_shown_fps) or 0;
            if (kind == 'fg' or kind == 'sw') and shown > 0 then fps_text = fps_text .. ('\n%s %.0f'):format(kind:upper(), shown); end
        end
        fps_since, fps_frames = t, 0;
    end
    if saved.show_fps ~= '1' or not fps_text then return; end
    imgui.SetNextWindowPos({ 10, 10 }, ImGuiCond_FirstUseEver or 0);
    if imgui.SetNextWindowBgAlpha then imgui.SetNextWindowBgAlpha(0.6); end
    if imgui.Begin('##xiris_fps', fps_open, FPS_FLAGS) then imgui.TextUnformatted(fps_text); end
    imgui.End();
end

local function row(r)
    if r.kind == 'heading' then imgui.Separator(); imgui.TextUnformatted(r.label); return; end
    if r.kind == 'state' then imgui.TextDisabled(r.label); return; end
    if r.indent > 0 then imgui.Indent(r.indent * 16); end
    imgui.BeginDisabled(r.off);
    if r.kind == 'toggle' then
        local t = { num(r.key) ~= 0 };
        if imgui.Checkbox(r.label, t) then set(r.key, t[1]); end
        if right_clicked(r) then to_default(r.key); end
    elseif r.kind == 'slider' then
        local t = { num(r.key) * r.scale };
        if imgui.SliderFloat(r.label, t, r.lo, r.hi, r.fmt, ImGuiSliderFlags_AlwaysClamp or 0) then set(r.key, t[1] / r.scale, false); end
        if imgui.IsItemDeactivatedAfterEdit() then remember(r.key); end
        if right_clicked(r) then to_default(r.key); end
    elseif r.kind == 'choice' then
        local current, preview = num(r.key), nil;
        for _, it in ipairs(r.items) do if it[1] == current then preview = it[2]; end end
        local opened = imgui.BeginCombo(r.label, preview or r.none or tostring(current), 0);
        if right_clicked(r) then to_default(r.key); end
        if opened then
            for _, it in ipairs(r.items) do if imgui.Selectable(it[2], it[1] == current) then pick(r.key, it[1]); end end
            imgui.EndCombo();
        end
    elseif r.kind == 'modes' then
        imgui.TextUnformatted(r.label);
        for i, name in ipairs(DLSS_NAMES) do
            if i == 2 and r.dlaa then name = r.dlaa; end   -- (FSR's Native AA in DLAA's place)
            if imgui.RadioButton(name .. '##' .. r.key, num(r.key) == i - 1) then pick(r.key, i - 1); end
            if right_clicked(r) then to_default(r.key); end
            if i < #DLSS_NAMES then imgui.SameLine(); end
        end
    elseif r.kind == 'view' then
        imgui.TextUnformatted(r.label .. ':');
        local n = 0;   -- (three a line, each group on its own lines under its name)
        for _, it in ipairs(r.items) do
            if it[4] then imgui.TextDisabled(it[4]); n = 0; end
            if n % 3 ~= 0 then imgui.SameLine(); end
            n = n + 1;
            if imgui.RadioButton(it[2] .. '##view', num(r.key) == it[1]) and num(r.key) ~= it[1] then send('view ' .. it[3]); end
        end
    elseif r.kind == 'button' then
        if imgui.Button(r.label) then r.act(set, send); end
    end
    imgui.EndDisabled();
    if r.help then imgui.ShowHelp(r.help); end
    if r.note then imgui.TextDisabled('    ' .. r.note); end
    if r.indent > 0 then imgui.Unindent(r.indent * 16); end
end

-- What the game itself lacks, in the renderer's words: a zone it could not load, a game with 2 GB of memory.
local NOTICES = { 'state_zone_notice', 'state_memory_notice' };
local function panel()
    for _, k in ipairs(NOTICES) do if (values[k] or '') ~= '' then imgui.TextWrapped(values[k]); end end
    -- The renderer's second program (lighting and upscaling) stopped: it starts again by itself, three times at most,
    -- unless its file is missing or another version's (R.helper_stopped).
    if values.state_helper == 'stopped' then
        local text, restart = R.helper_stopped(values);
        imgui.TextWrapped(text);
        if restart and imgui.Button('Restart Lighting & Upscaling') then send('helper on'); end
    end
    if imgui.BeginTabBar('##xiris_tabs', 0) then
        for _, tab in ipairs(R.TABS) do
            local flags = select_tab == tab[1] and (ImGuiTabItemFlags_SetSelected or 0) or 0;
            local away = tab.vr and values.state_vr ~= '1';   -- (the VR tab outside the headset: there, greyed)
            if away then imgui.BeginDisabled(true); end
            local shown = imgui.BeginTabItem(tab[2], nil, flags);
            if away then imgui.EndDisabled(); end
            if shown then
                for _, r in ipairs(R.rows(tab[1], values)) do row(r); end
                imgui.EndTabItem();
            end
        end
        imgui.EndTabBar();
    end
    select_tab = nil;
    imgui.Separator();
    imgui.TextDisabled(save_failed and 'Changes could not be saved for the next start.' or not character and 'Changes apply at once. Log in to save them for your character.'
        or 'Changes apply at once and are saved. Right-click a setting to reset it.');
    imgui.SameLine();
    if imgui.Button('Reset to Defaults') then imgui.OpenPopup('##xiris_reset'); end
    imgui.ShowHelp('Every setting back to XIris\'s starting values, at once and at the next start. The VR tab\'s headset placement settings are kept.');
    if imgui.BeginPopup('##xiris_reset') then
        imgui.TextUnformatted('Put every setting back to XIris\'s starting values?');
        if imgui.Button('Reset Everything##xiris_reset') then reset_all(); imgui.CloseCurrentPopup(); end
        imgui.SameLine();
        if imgui.Button('Cancel##xiris_reset') then imgui.CloseCurrentPopup(); end
        imgui.EndPopup();
    end
    copy_row();
end

local function draw()
    if not open[1] then return; end
    if now_ms() - values_at >= 250 and connect() then read_values(); end
    imgui.SetNextWindowSize({ 560, 0 }, ImGuiCond_FirstUseEver);
    if imgui.Begin('XIris', open, ImGuiWindowFlags_AlwaysAutoResize or 0) then
        if not connect() then
            imgui.TextWrapped('This game is not running XIris.');
        elseif values.ready ~= '1' then
            imgui.TextUnformatted('XIris is starting.');
        else
            panel();
        end
    end
    imgui.End();
end

-- A zone the game could not load is said on the screen too, with the panel shut (asked once a second then).
local notice_open = { true };
local NOTICE_FLAGS = bit.band(FPS_FLAGS, bit.bnot(ImGuiWindowFlags_AlwaysAutoResize or 0));   -- (wrapped at its set width)
local function zone_notice()
    if open[1] then return; end
    if now_ms() - values_at >= 1000 and connect() then read_values(); end
    if (values.state_zone_notice or '') == '' then return; end
    imgui.SetNextWindowPos({ 10, 60 }, ImGuiCond_FirstUseEver or 0);
    imgui.SetNextWindowSize({ 420, 0 }, ImGuiCond_Always or 0);
    if imgui.Begin('##xiris_notice', notice_open, NOTICE_FLAGS) then imgui.TextWrapped(values.state_zone_notice); end
    imgui.End();
end

ashita.events.register('load', 'xiris_load', follow_character);
ashita.events.register('command', 'xiris_command', function(e)
    local text = e.command:lower() .. ' ';
    -- The retired XIris VR add-on's commands: its settings are the VR tab's now. /xirisvr opens it; /xirisvr <setting>
    -- <number>, recenter, restart and save go to the renderer as before (a setting saved at once).
    local vrline = text:match('^/xirisvr%s+(.-)%s*$');
    if vrline then
        e.blocked = true;
        if vrline == '' or vrline == 'settings' or vrline == 'show' then open[1], select_tab, values_at = true, 'vr', -1e9; return; end
        if vrline == 'hide' then open[1] = false; return; end
        if connect() and vr(vrline) and vrline ~= 'save' and vrline ~= 'recenter' and vrline ~= 'restart' then vr('save'); end
        return;
    end
    local line = text:match('^/xiris%s+(.-)%s*$');
    if not line then return; end
    e.blocked = true;
    if line == 'fps' then set('show_fps', saved.show_fps ~= '1'); return; end
    if line == 'recenter' then if connect() then vr('recenter'); end return; end
    local tab = R.tab_of(line);   -- (a tab's word, old or new)
    if tab then open[1], select_tab, values_at = true, R.TABS[tab][1], -1e9; return; end
    open[1] = not open[1];
end);
ashita.events.register('d3d_present', 'xiris_present', function()
    follow_character();
    apply_saved();
    draw();
    frame_rate();
    zone_notice();
end);
