_addon.name = 'XIris'
_addon.author = 'KraturLabs'
_addon.version = '0.2'
_addon.commands = { 'xiris' }
-- The players' settings panel under Windower 4: //xiris opens and closes it, //xiris <tab> opens it on a tab. The tabs and
-- rows of the Ashita panel (xiris_rows.lua, the same file as addons/xiris's), and never a word in the chat. Windower's Lua
-- cannot call into d3d8.dll, so the panel talks to the renderer through a command file (src/native/command_file.hpp): one
-- line in look-command-<game>.txt, "ok" or "rejected" in its .result, every value in its .values. <game> is the game's
-- process id, which the renderer puts in XIRIS_GAME, so several games started from one folder (multiboxing) each talk to
-- their own; without it, the shared look-command.txt. The files sit beside d3d8.dll (beside pol.exe, a server's loader,
-- anywhere), whose folder the renderer puts in XIRIS_DIR; without it (a renderer from 1.0.7 or before), Windower's own
-- folder, where such a renderer serves them too once it finds Windower in the game. What a player changes is remembered
-- per character, in data\characters\<name>.txt, and sent again when that character logs in (one with no file of their own
-- starts from data\settings.txt, where the panel saved for everyone before). Copy From takes another character's. Reset to
-- Defaults puts every setting back to the renderer's start values ("defaults"), a middle-click one setting (from the start
-- values it lists: default_<key>).
local texts = require('texts')
local R = require('xiris_rows')

local DLSS_NAMES = { [0] = 'Off', 'DLAA', 'Quality', 'Balanced', 'Performance' }   -- the renderer's modes 0 to 4

local GAME = (os.getenv('XIRIS_GAME') or ''):match('^%d+$')
local CMD = (os.getenv('XIRIS_DIR') or windower.windower_path) .. (GAME and 'look-command-' .. GAME .. '.txt' or 'look-command.txt')
local RESULT, VALUES = CMD .. '.result', CMD .. '.values'
local box, open, rows, hovered, drag
local fps_box, fps_frames, fps_since, fps_ready = nil, 0, nil, false
local tab = 1
local waiting, queue, values, saved, applied, next_poll, next_refresh = nil, {}, {}, {}, false, 0, 0
local character, copy_from, next_who = nil, nil, 0   -- (the character logged in, nil before)
local function now() return os.clock() end   -- (on Windows the C library's clock is the time since the game started)
local function num(key) return tonumber(values[key]) or 0 end

local DATA = windower.addon_path .. 'data'
local function character_file(name) return DATA .. '\\characters\\' .. name .. '.txt' end
local function read_saved(path)
    local f = io.open(path, 'r')
    if not f then return nil end
    local s = {}
    for line in f:lines() do
        local k, v = line:match('^([%w_]+)=(%S+)')
        if k and tonumber(v) and (R.REMEMBER[k] or k == 'x' or k == 'y') then s[k] = v end
    end
    f:close()
    return s
end
local function write_saved()
    if not character then return end   -- (before login: in use, not saved)
    for _, dir in ipairs({ DATA, DATA .. '\\characters' }) do if not windower.dir_exists(dir) then windower.create_dir(dir) end end
    local f = io.open(character_file(character), 'w')
    if not f then return end
    for _, k in ipairs(R.ORDER) do if saved[k] then f:write(k, '=', saved[k], '\n') end end
    if saved.x then f:write('x=', saved.x, '\ny=', saved.y, '\n') end
    f:close()
end

local function read_values()
    local v = {}
    for line in io.lines(VALUES) do
        local k, val = line:match('^([%w_]+)=(.*)$')
        if k then v[k] = val end
    end
    for k in pairs(R.LOCAL) do v[k] = saved[k] or '0' end   -- (the panel's own, beside the renderer's)
    values = v
end
-- A change: shown at once, sent when the renderer has answered the one before (a newer one for the same setting takes
-- the older one's place), and remembered unless it is a check.
local function enqueue(key, line)
    for _, q in ipairs(queue) do if q.key == key then q.line = line; return end end
    queue[#queue + 1] = { key = key, line = line }
end
local function set(key, value)
    -- The headset's own settings (the VR tab): through the same command file ("headset <line>"), saved by the renderer.
    if R.HEADSET_ACTIONS[key] then
        for i, line in ipairs(R.HEADSET_ACTIONS[key]) do enqueue(key .. i, 'headset ' .. line) end
        return
    end
    value = tostring(value)
    values[key] = value
    if R.HEADSET[key] then enqueue(key, 'headset ' .. R.headset_line(key, value)); enqueue('headset_save', 'headset save'); return end
    if R.LOCAL[key] then saved[key] = value; write_saved(); return end
    enqueue(key, R.COMMANDS[key](value))
    if key == 'preset' then R.after_preset(saved, values) end
    if R.REMEMBER[key] then saved[key] = value; write_saved() end
end
local function send(line) enqueue(line, line) end
-- One setting back to its start value (a middle-click), and no longer saved. The renderer lists the start value of each
-- setting that has moved (default_<key>); the headset's own settings are left as they are.
local function to_default(key)
    if R.HEADSET[key] or R.HEADSET_ACTIONS[key] then return end
    local d = R.LOCAL[key] and '0' or values['default_' .. key]
    if d and d ~= values[key] then set(key, d) end
    if saved[key] then saved[key] = nil; write_saved() end
end
-- Reset to Defaults: a second click within 5 seconds puts every setting back to its start value; nothing saved after it
-- but the panel's place. The headset's own settings are kept.
local reset_armed
local function reset_click()
    if reset_armed and now() - reset_armed < 5 then
        reset_armed = nil
        send('defaults')
        saved = { x = saved.x, y = saved.y }
        write_saved()
    else
        reset_armed = now()
    end
end
-- At start, once the renderer is ready: what the player changed before, once.
local function apply_saved()
    if applied or values.ready ~= '1' then return end
    for _, k in ipairs(R.ORDER) do if saved[k] and not R.LOCAL[k] then enqueue(k, R.COMMANDS[k](saved[k])) end end
    applied = true
end
-- The character logged in, looked for twice a second: once known, what they changed before is sent; at a switch to another,
-- every setting goes back to its start value first. Their saved place for the panel too.
local place
local function follow_character(t)
    if t < next_who then return end
    next_who = t + 0.5
    local player = windower.ffxi.get_player()
    local name = player and player.name
    if not name or name == '' or name == character then return end
    if character then send('defaults') end
    character, copy_from, applied = name, nil, false
    saved = read_saved(character_file(name))
    if not saved then
        saved = read_saved(DATA .. '\\settings.txt') or {}
        if next(saved) then write_saved() end
    end
    if place then place() end
end
-- Copy From: the other characters with saved settings on this PC, and theirs taken in place of this character's (a second
-- click within 5 seconds), at once and from then on; the panel stays where it is.
local function others()
    local list = {}
    for _, file in ipairs(windower.get_dir and windower.get_dir(DATA .. '\\characters') or {}) do
        local name = file:match('^(.+)%.txt$')
        if name and name ~= character then list[#list + 1] = name end
    end
    table.sort(list)
    return list
end
local copy_armed
local function copy_click()
    if copy_armed and now() - copy_armed < 5 then
        copy_armed = nil
        local s = read_saved(character_file(copy_from))
        if not s then return end
        s.x, s.y = saved.x, saved.y
        saved, applied = s, false
        write_saved()
        send('defaults')
    else
        copy_armed = now()
    end
end
-- The renderer is asked while the panel is open, or until what was saved has been sent.
local function wanted()
    if open or saved.show_fps == '1' then return true end   -- (the frame rate's FG or SW line wants the renderer's count too)
    if applied then return false end
    for k in pairs(saved) do if R.REMEMBER[k] and not R.LOCAL[k] then return true end end
    return false
end

-- The FPS counter (//xiris fps): the game's frames, counted over each half second (FPS), and under it what
-- reaches the eye beside them, as the renderer counts it: frame generation's frames (FG) or the headset's moved pictures
-- (SW, spacewarp).
local function frame_rate()
    local t = now()
    if not fps_since then fps_since, fps_frames = t, 0 end
    fps_frames = fps_frames + 1
    if t - fps_since >= 0.5 then
        local text, kind, shown = ('FPS %.0f'):format(fps_frames / (t - fps_since)), values.state_shown, tonumber(values.state_shown_fps) or 0
        if (kind == 'fg' or kind == 'sw') and shown > 0 then text = text .. ('\n%s %.0f'):format(kind:upper(), shown) end
        fps_box:text(text)
        fps_since, fps_frames, fps_ready = t, 0, true
    end
    local want = saved.show_fps == '1' and fps_ready
    if want ~= fps_box:visible() then if want then fps_box:show() else fps_box:hide() end end
end

local redraw
local function poll()
    local t = now()
    if t < next_poll then return end   -- (the files are looked at 20 times a second, not every frame)
    next_poll = t + 0.05
    if waiting then
        local f = io.open(RESULT, 'r')
        if not f then   -- the renderer looks every 250 ms; without XIris nothing ever answers
            if open and values.ready ~= '1' then redraw() end
            return
        end
        f:close()
        waiting = nil
        read_values()   -- the renderer's own answer, rejected or not
        apply_saved()
        redraw()
        return
    end
    follow_character(t)
    if #queue == 0 and (wanted() or GAME) and t >= next_refresh then
        -- what the renderer found out by itself (a stopped helper, a zone the game could not load), or that it is ready
        -- for what was saved; every 5 s when nothing else wants it, in a game XIris runs in (its id given)
        queue[1] = { key = 'values', line = 'values' }
        next_refresh = t + (wanted() and 1 or 5)
    end
    local q = table.remove(queue, 1)
    if q then
        os.remove(RESULT)
        local f = io.open(CMD, 'w')
        f:write(q.line)
        f:close()
        waiting = { since = t }
    end
end

-- The rows: what is shown, and what a click (dir 1), a right-click or the wheel down (dir -1) does.
local function wrap(text, width)
    local lines, line = {}, ''
    for word in text:gmatch('%S+') do
        if #line + #word + 1 > width and line ~= '' then lines[#lines + 1], line = line, word
        else line = line == '' and word or line .. ' ' .. word end
    end
    if line ~= '' then lines[#lines + 1] = line end
    return lines
end
local function colour(r, g, b, s) return ('\\cs(%d, %d, %d)%s\\cr'):format(r, g, b, s) end
-- The item of a list after the current one (dir 1) or before it (dir -1), round the ends; from outside it, the first or last.
local function cycle(items, current, dir)
    for i, it in ipairs(items) do if it[1] == current then return items[(i - 1 + dir) % #items + 1] end end
    return items[dir > 0 and 1 or #items]
end
local function named(items, current, none)
    for _, it in ipairs(items) do if it[1] == current then return it[2] end end
    return none or tostring(current)
end
local function build()
    local list = {}
    local function add(row) list[#list + 1] = row; return row end
    local function note(text, pad)
        pad = pad or ''
        for _, l in ipairs(wrap(text, 58 - #pad)) do add({ text = colour(160, 160, 160, '  ' .. pad .. l) }) end
    end
    add({ text = 'XIris' .. colour(160, 160, 160, '   drag here to move, //xiris to close'), title = true })
    -- what the game itself lacks, in the renderer's words: a zone it could not load, a game with 2 GB of memory
    for _, k in ipairs({ 'state_zone_notice', 'state_memory_notice' }) do if (values[k] or '') ~= '' then note(values[k]) end end
    if values.state_helper == 'stopped' then
        local text, restart = R.helper_stopped(values)
        note(text)
        if restart then add({ label = 'Restart Lighting & Upscaling', show = function() return '' end, act = function() send('helper on') end }) end
    end
    add({ label = 'Tab', show = function() return ('< %s >  (%d of %d)'):format(R.TABS[tab][2], tab, #R.TABS) end,
        act = function(dir) tab = (tab - 1 + dir) % #R.TABS + 1 end })
    for _, r in ipairs(R.rows(R.TABS[tab][1], values)) do
        local key, pad = r.key, ('  '):rep(r.indent or 0)   -- (the tab's first line, from M.rows itself, has none)
        local row = { label = pad .. r.label, help = r.help, off = r.off }
        if r.kind == 'toggle' or r.kind == 'slider' or r.kind == 'choice' or r.kind == 'modes' then row.key = key end   -- (a middle-click: its default)
        if r.kind == 'heading' then add({ text = colour(150, 190, 255, pad .. r.label) })
        elseif r.kind == 'state' then note(r.label, pad)
        elseif r.kind == 'toggle' then
            row.show = function() return num(key) ~= 0 and 'On' or 'Off' end
            row.act = function() set(key, num(key) ~= 0 and 0 or 1) end
        elseif r.kind == 'slider' then
            row.show = function() return '< ' .. r.fmt:format(num(key) * r.scale) .. ' >' end
            row.act = function(dir)   -- steps counted from the low end, so both ends are reached
                local v = r.lo + math.floor((num(key) * r.scale - r.lo) / r.step + 0.5) * r.step + dir * r.step
                set(key, ('%.3f'):format(math.max(r.lo, math.min(r.hi, v)) / r.scale))
            end
        elseif r.kind == 'choice' then
            row.show = function() return '< ' .. named(r.items, num(key), r.none) .. ' >' end
            row.act = function(dir) set(key, cycle(r.items, num(key), dir)[1]) end
        elseif r.kind == 'modes' then
            row.show = function() return '< ' .. (num(key) == 1 and r.dlaa or DLSS_NAMES[num(key)] or '?') .. ' >' end   -- (FSR: Native AA)
            -- round the ends, so never the mode in use again (DLSS would start anew)
            row.act = function(dir) set(key, (num(key) + dir) % 5) end
        elseif r.kind == 'view' then   -- a check: sent, never remembered
            row.show = function() return '< ' .. named(r.items, num(key)) .. ' >' end
            row.act = function(dir)
                local it = cycle(r.items, num(key), dir)
                values[key] = tostring(it[1])
                enqueue(key, 'view ' .. it[3])
            end
        elseif r.kind == 'button' then
            row.show = function() return '' end
            row.act = function() r.act(set, send) end
        end
        if row.show then
            add(row)
            if r.note then note(r.note, pad .. '  ') end
        end
    end
    local armed = reset_armed and now() - reset_armed < 5
    add({ label = armed and 'Reset to Defaults: click again to reset everything' or 'Reset to Defaults', show = function() return '' end,
        help = 'Every setting back to XIris\'s starting values, at once and at the next start. The VR tab\'s headset placement settings are kept.',
        act = reset_click, click_only = true })
    if not character then note('Changes apply at once; log in to save them.'); return list end
    note('Settings for ' .. character .. '.')
    local names = others()
    if #names == 0 then return list end
    local at = 1
    for i, n in ipairs(names) do if n == copy_from then at = i end end
    copy_from = names[at]
    add({ label = 'Copy From', show = function() return '< ' .. copy_from .. ' >' end,
        help = 'Another character\'s saved settings: the characters that changed a setting in XIris on this PC.',
        act = function(dir) copy_from = names[(at - 1 + dir) % #names + 1]; copy_armed = nil end })
    armed = copy_armed and now() - copy_armed < 5
    add({ label = armed and 'Copy: click again to replace ' .. character .. '\'s settings' or 'Copy ' .. copy_from .. '\'s Settings',
        show = function() return '' end, act = copy_click, click_only = true,
        help = 'Replaces ' .. character .. '\'s settings with ' .. copy_from .. '\'s, at once and at every login. The VR tab\'s headset placement settings are kept.' })
    return list
end

local HELP_LINES = 6
function redraw()
    if not open then box:hide(); return end
    local lines
    if values.ready ~= '1' then
        local silent = not values.format and waiting and now() - waiting.since > 1.5   -- (it answers within 250 ms)
        rows, lines = {}, { 'XIris', colour(160, 160, 160, silent and 'XIris is not running in this game.'
            or 'XIris is starting.') }
    else
        rows, lines = build(), {}
        for i, row in ipairs(rows) do
            if row.label then
                local value = row.show()
                local text = '  ' .. row.label .. (value ~= '' and ':  ' .. value or '')
                if row.off then text = colour(110, 110, 110, text)
                elseif i == hovered then text = colour(255, 230, 120, text) end
                row.text = text
            end
            lines[i] = row.text
        end
        local help = rows[hovered] and rows[hovered].help and wrap(rows[hovered].help, 58) or {}
        for i = 1, HELP_LINES do lines[#lines + 1] = colour(200, 200, 200, help[i] or ' ') end
        lines[#lines + 1] = colour(140, 140, 140, 'Click: on, off, more or next.  Right-click or wheel down: back.  Middle-click: default.')
    end
    box:text(table.concat(lines, '\n'))
    box:show()
end

-- The row under the mouse, from the box's top and its height shared by its lines.
local function row_at(y)
    local _, top = box:pos()
    local _, height = box:extents()
    local count = select(2, box:text():gsub('\n', '')) + 1
    return math.floor((y - top) / (height / count)) + 1
end

windower.register_event('mouse', function(type, x, y, delta, blocked)
    if blocked or not open then return end
    if drag then
        if type == 0 then box:pos(x - drag.dx, y - drag.dy); return true end
        if type == 2 then
            drag = nil
            saved.x, saved.y = box:pos()
            write_saved()
            return true
        end
    end
    if not box:hover(x, y) then
        if hovered then hovered = nil; redraw() end
        return
    end
    local i = row_at(y)
    if type == 0 then
        if i ~= hovered then hovered = i; redraw() end
        return
    end
    local row = rows[i]
    if type == 1 and i == 1 then
        local px, py = box:pos()
        drag = { dx = x - px, dy = y - py }
    elseif row and row.act and not row.off and (type == 1 or ((type == 4 or type == 10) and not row.click_only)) then
        row.act((type == 4 or (type == 10 and delta < 0)) and -1 or 1)
        redraw()
    elseif row and row.key and not row.off and type == 7 then   -- the middle button: the setting's default
        to_default(row.key)
        redraw()
    end
    return true   -- the game never gets a click meant for the panel (nor its release)
end)

windower.register_event('addon command', function(word)
    word = word and word:lower()
    if word == 'fps' then set('show_fps', saved.show_fps == '1' and 0 or 1); redraw(); return end
    local i = word and R.tab_of(word)   -- (a tab's word, old or new)
    if i then open, tab, next_refresh = true, i, 0; redraw(); return end
    open, next_refresh = not open, 0
    redraw()
end)
-- A zone the game could not load is said on the screen too, with the panel shut.
local notice_box, notice_text
local function zone_notice()
    local text = not open and values.state_zone_notice or ''
    if text == notice_text then return end
    notice_text = text
    notice_box:text(table.concat(wrap(text, 60), '\n'))
    if text ~= '' then notice_box:show() else notice_box:hide() end
end
windower.register_event('prerender', function() poll(); frame_rate(); zone_notice() end)
-- The saved place, kept on the screen: one saved in a wider window (flat at 5120 wide, then the headset's 2560) drew the
-- panel past the window's edge, where nobody could see or drag it.
local function on_screen(v, size, keep, fallback)   -- (keep: how much of the panel must fit: its width, or its top)
    v = tonumber(v) or fallback
    return math.max(0, math.min(v, size - keep))
end
function place()
    local s = windower.get_windower_settings and windower.get_windower_settings() or {}
    local w, h = s.ui_x_res or s.x_res or 1920, s.ui_y_res or s.y_res or 1080
    box:pos(on_screen(saved.x, w, 480, 200), on_screen(saved.y, h, 240, 200))
end
windower.register_event('load', function()
    box = texts.new('', { pos = { x = 200, y = 200 }, bg = { alpha = 210, red = 18, green = 20, blue = 28 },
        flags = { draggable = false }, text = { size = 11, font = 'Arial' }, padding = 0 })
    follow_character(now())
    fps_box = texts.new('', { pos = { x = 10, y = 10 }, bg = { alpha = 150, red = 18, green = 20, blue = 28 },
        flags = { draggable = true }, text = { size = 11, font = 'Arial' }, padding = 2 })
    notice_box = texts.new('', { pos = { x = 10, y = 60 }, bg = { alpha = 210, red = 18, green = 20, blue = 28 },
        flags = { draggable = true }, text = { size = 11, font = 'Arial' }, padding = 4 })
end)
windower.register_event('unload', function() box:destroy(); fps_box:destroy(); notice_box:destroy() end)
