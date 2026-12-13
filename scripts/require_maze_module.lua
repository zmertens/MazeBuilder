-- require_module.lua: LuaJIT FFI bindings for the MazeBuilder maze state tree (TreeMap-style BST)
--
-- Usage
--   As a module:      local states = require("require_module")   -- library is loaded lazily
--   As a script:      luajit require_module.lua                    -- runs a self-check and prints a maze
--   In LÖVE (11.x):   main.lua containing  require("require_module").run_love_example()
--
-- The library (maze.dll / maze.so) is found in MAZE_MODULE_DIR, else on the system search path.
-- Call states.load("/full/path/to/maze.dll") to choose it explicitly.
--
-- Memory: every native allocation is owned by a tree handle registered with ffi.gc, so the Lua GC
-- frees the tree and all of its nodes. Results are copied into plain Lua tables immediately, so no
-- borrowed C pointers escape this module.

local ffi = require("ffi")

-- Guarded so the file can be loaded more than once per Lua state (e.g. hot reload)
if not pcall(ffi.typeof, "mb_state_view") then
ffi.cdef [[
typedef struct mb_state_tree mb_state_tree;
typedef struct mb_state_view {
    double epoch;
    const char *b64;
    size_t b64_len;
    const size_t *action_ids;
    size_t action_count;
    size_t depth;
} mb_state_view;
typedef enum mb_traversal { MB_IN_ORDER = 0, MB_PRE_ORDER = 1, MB_POST_ORDER = 2 } mb_traversal;

mb_state_tree *mb_tree_new(void);
void   mb_tree_free(mb_state_tree *tree);
size_t mb_tree_size(const mb_state_tree *tree);
size_t mb_tree_height(const mb_state_tree *tree);
size_t mb_tree_clear(mb_state_tree *tree);
int    mb_tree_put(mb_state_tree *tree, const char *b64, double epoch, const size_t *ids, size_t n);
int    mb_tree_put_maze(mb_state_tree *tree, const char *args, double epoch, const size_t *ids, size_t n,
                        mb_state_view *out);
bool   mb_tree_update(mb_state_tree *tree, const char *b64, double epoch, const size_t *ids, size_t n);
bool   mb_tree_remove(mb_state_tree *tree, const char *b64, double epoch);
bool   mb_tree_get(const mb_state_tree *tree, const char *b64, double epoch, mb_state_view *out);
bool   mb_tree_first(const mb_state_tree *tree, mb_state_view *out);
bool   mb_tree_last(const mb_state_tree *tree, mb_state_view *out);
bool   mb_tree_lower(const mb_state_tree *tree, const char *b64, double epoch, mb_state_view *out);
bool   mb_tree_floor(const mb_state_tree *tree, const char *b64, double epoch, mb_state_view *out);
bool   mb_tree_ceiling(const mb_state_tree *tree, const char *b64, double epoch, mb_state_view *out);
bool   mb_tree_higher(const mb_state_tree *tree, const char *b64, double epoch, mb_state_view *out);
bool   mb_tree_successor(const mb_state_tree *tree, const char *b64, double epoch, mb_state_view *out);
bool   mb_tree_predecessor(const mb_state_tree *tree, const char *b64, double epoch, mb_state_view *out);
bool   mb_tree_poll_first(mb_state_tree *tree, mb_state_view *out);
bool   mb_tree_poll_last(mb_state_tree *tree, mb_state_view *out);
size_t mb_tree_walk(const mb_state_tree *tree, mb_traversal order, mb_state_view *out, size_t capacity);
size_t mb_tree_range(const mb_state_tree *tree,
                     const char *from_b64, double from_epoch, bool from_inclusive,
                     const char *to_b64, double to_epoch, bool to_inclusive,
                     mb_state_view *out, size_t capacity);
size_t mb_tree_to_json(mb_state_tree *tree, int indent, char *buffer, size_t capacity);
int    mb_tree_from_json(mb_state_tree *tree, const char *json);
bool   mb_state_is_base64(const char *b64);
int    mb_state_compare(const char *a_b64, double a_epoch, const char *b_b64, double b_epoch);
size_t mb_state_decode(const char *b64, char *buffer, size_t capacity);
]]
end

-- True when executed as a script rather than loaded with require()
local is_main = not pcall(debug.getlocal, 4, 1)

local M = {}
M.IN_ORDER, M.PRE_ORDER, M.POST_ORDER = 0, 1, 2

local lib

local function default_library_path()
    local dir = os.getenv("MAZE_MODULE_DIR")
    if not dir then return "maze" end
    return dir .. "/maze." .. (ffi.os == "Windows" and "dll" or "so")
end

function M.load(path)
    lib = ffi.load(path or default_library_path())
    return M
end

local function native()
    if not lib then M.load() end
    return lib
end

-- One scratch view is enough: it is copied into a table before the next C call
local scratch = ffi.new("mb_state_view")

local function to_entry(v)
    local actions = {}
    for i = 0, tonumber(v.action_count) - 1 do
        actions[#actions + 1] = tonumber(v.action_ids[i])
    end
    return {
        b64 = ffi.string(v.b64, v.b64_len),
        epoch = v.epoch,
        actions = actions,
        depth = tonumber(v.depth),
    }
end

local function to_ids(actions)
    local n = actions and #actions or 0
    if n == 0 then return nil, 0 end
    local ids = ffi.new("size_t[?]", n)
    for i = 1, n do ids[i - 1] = actions[i] end
    return ids, n
end

local function views_to_entries(views, n)
    local out = {}
    for i = 0, n - 1 do out[#out + 1] = to_entry(views[i]) end
    return out
end

local Tree = {}
Tree.__index = Tree

function M.new()
    local c = native()
    local handle = c.mb_tree_new()
    if handle == nil then error("mb_tree_new failed") end
    return setmetatable({ _h = ffi.gc(handle, c.mb_tree_free) }, Tree)
end

-- Optional: release native memory now instead of waiting for the GC
function Tree:free()
    if self._h ~= nil then
        lib.mb_tree_free(ffi.gc(self._h, nil))
        self._h = nil
    end
end

function Tree:size() return tonumber(lib.mb_tree_size(self._h)) end
function Tree:height() return tonumber(lib.mb_tree_height(self._h)) end
function Tree:is_empty() return self:size() == 0 end
function Tree:clear() return tonumber(lib.mb_tree_clear(self._h)) end

local PUT_RESULT = { [1] = "inserted", [0] = "replaced" }

-- TreeMap.put: returns "inserted", "replaced", or nil when b64/epoch is invalid
function Tree:put(b64, epoch, actions)
    local ids, n = to_ids(actions)
    return PUT_RESULT[lib.mb_tree_put(self._h, b64, epoch, ids, n)]
end

-- Generate a maze from CLI args (e.g. "--rows=8 --columns=8 --seed=3 --base64") and store it.
-- Returns the stored entry and "inserted"/"replaced", or nil on failure.
function Tree:put_maze(args, epoch, actions)
    local ids, n = to_ids(actions)
    local rc = lib.mb_tree_put_maze(self._h, args, epoch, ids, n, scratch)
    if rc < 0 then return nil end
    return to_entry(scratch), PUT_RESULT[rc]
end

function Tree:update(b64, epoch, actions)
    local ids, n = to_ids(actions)
    return lib.mb_tree_update(self._h, b64, epoch, ids, n)
end

function Tree:remove(b64, epoch) return lib.mb_tree_remove(self._h, b64, epoch) end
function Tree:contains(b64, epoch) return lib.mb_tree_get(self._h, b64, epoch, nil) end

local function keyed(fn_name)
    return function(self, b64, epoch)
        if lib[fn_name](self._h, b64, epoch, scratch) then return to_entry(scratch) end
    end
end

local function unkeyed(fn_name)
    return function(self)
        if lib[fn_name](self._h, scratch) then return to_entry(scratch) end
    end
end

Tree.get = keyed("mb_tree_get")
Tree.lower = keyed("mb_tree_lower")
Tree.floor = keyed("mb_tree_floor")
Tree.ceiling = keyed("mb_tree_ceiling")
Tree.higher = keyed("mb_tree_higher")
Tree.successor = keyed("mb_tree_successor")
Tree.predecessor = keyed("mb_tree_predecessor")
Tree.first = unkeyed("mb_tree_first")
Tree.last = unkeyed("mb_tree_last")
Tree.poll_first = unkeyed("mb_tree_poll_first")
Tree.poll_last = unkeyed("mb_tree_poll_last")

-- order: M.IN_ORDER (sorted), M.PRE_ORDER (hierarchy / save order), M.POST_ORDER (leaves first)
function Tree:walk(order)
    local n = self:size()
    if n == 0 then return {} end
    local views = ffi.new("mb_state_view[?]", n)
    lib.mb_tree_walk(self._h, order or M.IN_ORDER, views, n)
    return views_to_entries(views, n)
end

-- TreeMap.subMap(from, from_inclusive, to, to_inclusive); defaults to [from, to)
function Tree:range(from_b64, from_epoch, to_b64, to_epoch, from_inclusive, to_inclusive)
    if from_inclusive == nil then from_inclusive = true end
    if to_inclusive == nil then to_inclusive = false end
    local n = tonumber(lib.mb_tree_range(self._h, from_b64, from_epoch, from_inclusive,
        to_b64, to_epoch, to_inclusive, nil, 0))
    if n == 0 then return {} end
    local views = ffi.new("mb_state_view[?]", n)
    lib.mb_tree_range(self._h, from_b64, from_epoch, from_inclusive, to_b64, to_epoch, to_inclusive, views, n)
    return views_to_entries(views, n)
end

-- Every state recorded for one maze, ordered by epoch
function Tree:history(b64)
    return self:range(b64, -math.huge, b64, math.huge, true, true)
end

function Tree:to_json(indent)
    indent = indent or -1
    local len = tonumber(lib.mb_tree_to_json(self._h, indent, nil, 0))
    local buf = ffi.new("char[?]", len + 1)
    lib.mb_tree_to_json(self._h, indent, buf, len + 1)
    return ffi.string(buf, len)
end

-- TreeMap.putAll from JSON: returns the number of states loaded, or nil if the JSON is invalid
function Tree:from_json(json)
    local n = lib.mb_tree_from_json(self._h, json)
    if n >= 0 then return n end
end

function M.is_base64(b64) return native().mb_state_is_base64(b64) end

-- -1, 0, 1 using the tree's (base64 alphabet, epoch) ordering
function M.compare(a_b64, a_epoch, b_b64, b_epoch)
    return native().mb_state_compare(a_b64, a_epoch, b_b64, b_epoch)
end

-- Decode a stored state back into printable maze text
function M.decode(b64)
    local c = native()
    local len = tonumber(c.mb_state_decode(b64, nil, 0))
    if len == 0 then return nil end
    local buf = ffi.new("char[?]", len + 1)
    c.mb_state_decode(b64, buf, len + 1)
    return ffi.string(buf, len)
end

-- ---------------------------------------------------------------------------
-- LÖVE2D example: difficulty and scoring derived from maze state history
--
-- Controls
--   N          new level (generates a bigger maze each time)
--   H          use a hint on the current state (score penalty)
--   Space      mark the current maze solved (scores it)
--   Left/Right predecessor / successor state (in-order)
--   Tab        cycle hierarchy view: in-order / pre-order / post-order
--   Delete     remove the current state
--   S / L      save / load all states as JSON (love.filesystem save directory)
-- ---------------------------------------------------------------------------

-- Game-defined enum values stored in each state's action ids
M.ACTION = { FADE_IN = 1, SLIDE = 2, HINT = 3, SOLVED = 4 }

local function has_action(entry, id)
    for _, a in ipairs(entry.actions) do
        if a == id then return true end
    end
    return false
end

-- Larger mazes encode to longer base64, so b64 length is a cheap difficulty measure
function M.difficulty(entry)
    return math.max(1, math.floor(#entry.b64 / 64))
end

-- Difficulty bonus minus time since the first state of this maze, minus 250 per hint
function M.score(tree, entry)
    local history = tree:history(entry.b64)
    local hints = 0
    for _, e in ipairs(history) do
        if has_action(e, M.ACTION.HINT) then hints = hints + 1 end
    end
    local elapsed = entry.epoch - history[1].epoch
    return math.max(0, math.floor(M.difficulty(entry) * 1000 - elapsed * 10 - hints * 250))
end

function M.run_love_example()
    assert(love, "run_love_example() must be called from a LÖVE main.lua")
    local ACTION = M.ACTION
    local ACTION_NAME = {}
    for name, id in pairs(ACTION) do ACTION_NAME[id] = name end
    local ORDERS = {
        { id = M.IN_ORDER, name = "in-order" },
        { id = M.PRE_ORDER, name = "pre-order" },
        { id = M.POST_ORDER, name = "post-order" },
    }

    local tree       -- GC-owned native tree; no manual free required
    local current    -- plain Lua table copied out of the tree
    local level, order_index, total_score, message = 0, 1, 0, ""
    local epoch0     -- wall-clock seconds at love.timer zero

    local function now() return epoch0 + love.timer.getTime() end

    local function new_level()
        level = level + 1
        local size = 3 + level
        local args = string.format("--rows=%d --columns=%d --seed=%d --base64", size, size,
            love.math.random(1, 1e6))
        local action = (level % 2 == 0) and ACTION.SLIDE or ACTION.FADE_IN
        local entry = tree:put_maze(args, now(), { action })
        if entry then
            current = entry
            message = string.format("level %d, difficulty %d", level, M.difficulty(entry))
        else
            message = "maze generation failed: " .. args
        end
    end

    local function focus(entry)
        if entry then current = entry end
    end

    local function actions_text(entry)
        local names = {}
        for _, a in ipairs(entry.actions) do names[#names + 1] = ACTION_NAME[a] or tostring(a) end
        return table.concat(names, ",")
    end

    -- LÖVE's default font is proportional; place each character on a fixed grid instead
    local function draw_text_grid(text, x, y, cell_w, cell_h)
        local row = 0
        for line in (text .. "\n"):gmatch("(.-)\r?\n") do
            for col = 1, #line do
                love.graphics.print(line:sub(col, col), x + (col - 1) * cell_w, y + row * cell_h)
            end
            row = row + 1
        end
    end

    function love.load()
        epoch0 = os.time() - love.timer.getTime()
        tree = M.new()
        new_level()
    end

    function love.keypressed(key)
        if key == "n" then
            new_level()
        elseif not current then
            return
        elseif key == "h" then
            -- Record the hint as a new state of the same maze so history keeps timing information
            local hinted_at = now()
            tree:put(current.b64, hinted_at, { ACTION.HINT })
            current = tree:get(current.b64, hinted_at)
            message = "hint used"
        elseif key == "space" then
            local solved_at = now()
            tree:put(current.b64, solved_at, { ACTION.SOLVED })
            current = tree:get(current.b64, solved_at)
            local points = M.score(tree, current)
            total_score = total_score + points
            message = string.format("solved! +%d", points)
        elseif key == "left" then
            focus(tree:predecessor(current.b64, current.epoch))
        elseif key == "right" then
            focus(tree:successor(current.b64, current.epoch))
        elseif key == "tab" then
            order_index = order_index % #ORDERS + 1
        elseif key == "delete" then
            local b64, epoch = current.b64, current.epoch
            tree:remove(b64, epoch)
            current = tree:floor(b64, epoch) or tree:first()
        elseif key == "s" then
            love.filesystem.write("maze_states.json", tree:to_json(2))
            message = "saved " .. tree:size() .. " states to " .. love.filesystem.getSaveDirectory()
        elseif key == "l" then
            local json = love.filesystem.read("maze_states.json")
            local loaded = M.new()
            local count = json and loaded:from_json(json)
            if count then
                tree = loaded -- the previous tree is now unreachable and freed by the GC
                current = tree:last()
                message = "loaded " .. count .. " states"
            else
                message = "no valid save found"
            end
        end
    end

    function love.draw()
        local g = love.graphics
        g.print(string.format("states: %d  height: %d  score: %d   %s",
            tree:size(), tree:height(), total_score, message), 10, 10)

        if current then
            draw_text_grid(M.decode(current.b64) or "?", 10, 40, 8, 14)
            g.print(string.format("epoch %.2f  depth %d  difficulty %d  actions [%s]",
                current.epoch, current.depth, M.difficulty(current), actions_text(current)), 10, 560)
        end

        -- Hierarchical view: depth from the walk is used as indentation
        local order = ORDERS[order_index]
        local x, y = 420, 40
        g.print("tree (" .. order.name .. ")", x, y)
        for _, e in ipairs(tree:walk(order.id)) do
            y = y + 16
            if y > 580 then break end
            local marker = (current and e.b64 == current.b64 and e.epoch == current.epoch) and "> " or "  "
            g.print(string.format("%s%s%s.. @%.1f [%s]", marker, string.rep("  ", e.depth),
                e.b64:sub(1, 8), e.epoch - epoch0, actions_text(e)), x, y)
        end
    end
end

-- ---------------------------------------------------------------------------
-- Script mode: self-check the bindings and print a generated maze
-- ---------------------------------------------------------------------------
if is_main then
    local t = M.new()
    local lvl, how = t:put_maze("--rows=5 --columns=5 --algo=dfs --seed=1 --base64", 100, { M.ACTION.FADE_IN })
    assert(lvl and how == "inserted", "put_maze failed")
    assert(t:put(lvl.b64, 130, { M.ACTION.HINT }) == "inserted")
    assert(t:put(lvl.b64, 160, { M.ACTION.SOLVED }) == "inserted")
    assert(t:put(lvl.b64, 160, { M.ACTION.SOLVED, M.ACTION.SLIDE }) == "replaced")
    assert(t:put("not base64!", 1) == nil)
    assert(t:put("QQ==", 50) == "inserted")

    local history = t:history(lvl.b64)
    assert(#history == 3 and history[3].actions[2] == M.ACTION.SLIDE, "history")
    assert(t:successor(lvl.b64, 100).epoch == 130 and t:predecessor(lvl.b64, 130).epoch == 100)
    assert(t:floor(lvl.b64, 150).epoch == 130 and t:higher(lvl.b64, 130).epoch == 160)
    for _, order in ipairs({ M.IN_ORDER, M.PRE_ORDER, M.POST_ORDER }) do assert(#t:walk(order) == 4) end

    local copy = M.new()
    assert(copy:from_json(t:to_json()) == 4 and copy:height() == t:height(), "json round trip")
    assert(copy:from_json("[1") == nil)

    assert(t:remove(lvl.b64, 130) and not t:contains(lvl.b64, 130) and t:size() == 3)
    assert(t:poll_first() and t:size() == 2)

    print(M.decode(lvl.b64))
    print(string.format("states: %d  difficulty: %d  score: %d", t:size(), M.difficulty(lvl),
        M.score(t, t:get(lvl.b64, 160))))
end

return M
