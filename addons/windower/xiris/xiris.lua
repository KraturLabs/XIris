_addon.name = 'XIris'
_addon.author = 'KraturLabs'
_addon.version = '1.0'
_addon.commands = { 'xiris' }
-- The settings panel is XIris's own: the renderer draws it, the same under Windower and Ashita (src/native/panel). This
-- add-on only passes //xiris on and says which character is logged in, so each keeps their own settings (beside
-- d3d8.dll, xiris\settings\characters\<name>.txt). //xiris opens and closes the panel; //xiris <tab> opens it on a tab
-- ("sun", "pt", "vr"...); //xiris fps shows the FPS counter. The settings this add-on's own panel saved before (its data
-- folder) come over once. Windower's Lua cannot call into d3d8.dll, so the lines go through the renderer's command file
-- (src/native/command_file.hpp): one line in look-command-<game>.txt, "ok" or "rejected" in its .result. <game> is the
-- game's process id, which the renderer puts in XIRIS_GAME; the files sit beside d3d8.dll, whose folder it puts in
-- XIRIS_DIR (without them, from a renderer of 1.0.7 or before: Windower's own folder and the shared look-command.txt).
local GAME = (os.getenv('XIRIS_GAME') or ''):match('^%d+$')
local CMD = (os.getenv('XIRIS_DIR') or windower.windower_path) .. (GAME and 'look-command-' .. GAME .. '.txt' or 'look-command.txt')
local RESULT = CMD .. '.result'
local queue, waiting, next_poll, next_who, character, told = {}, nil, 0, 0, nil, false
local function now() return os.clock() end

-- Said once in the chat when the panel cannot be reached: no XIris in this game, or one from before the panel was its own.
local function say(text)
    if told then return end
    told = true
    windower.add_to_chat(207, 'XIris: ' .. text)
end
-- One line at a time: the next is written once the renderer has answered the one before (it looks every 250 ms).
local function send(line) queue[#queue + 1] = line end
local function poll()
    local t = now()
    if t < next_poll then return end
    next_poll = t + 0.05
    if waiting then
        local f = io.open(RESULT, 'r')
        if not f then
            if t - waiting.since > 3 then say('this game is not running XIris.'); waiting = nil end
            return
        end
        local answer = f:read('*l')
        f:close()
        if answer == 'rejected' and waiting.line:match('^panel') then say('this XIris has no settings panel of its own: update XIris.') end
        waiting = nil
    end
    local line = table.remove(queue, 1)
    if not line then return end
    os.remove(RESULT)
    local f = io.open(CMD, 'w')
    if not f then return end
    f:write(line)
    f:close()
    waiting = { line = line, since = t }
end
-- The character logged in, looked for twice a second.
local function follow_character()
    local t = now()
    if t < next_who then return end
    next_who = t + 0.5
    local player = windower.ffxi.get_player()
    local name = player and player.name
    if not name or name == '' or name == character then return end
    character = name
    send('panel character ' .. name)
end

windower.register_event('addon command', function(...)
    send(('panel ' .. table.concat({ ... }, ' ')):lower():gsub('%s+$', ''))
end)
windower.register_event('prerender', function() follow_character(); poll() end)
windower.register_event('load', function() send('panel import ' .. windower.addon_path .. 'data') end)
