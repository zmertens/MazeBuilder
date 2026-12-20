-- require_maze_module.lua: LuaJIT FFI bindings for the MazeBuilder maze state tree (TreeMap-style BST)
--
-- Usage
--   As a module:      local states = require("require_maze_module") -- library is loaded lazily
--   As a script:      luajit require_maze_module.lua              -- runs a self-check and prints a maze
--   Console REPL:     luajit scripts/run_mazes.lua [library path]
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
-- Example difficulty and scoring derived from maze state history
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

function M.run_repl()
    local tree = M.new()
    local menu = [[
Maze states (in memory)
  1  Create a maze state
  2  List states
  3  Read a state
  4  Update a state's action IDs
  5  Delete a state
  h  Print menu
  q  Quit]]

    local function prompt(text)
        io.write(text)
        io.flush()
        return io.read("*l")
    end

    local function read_actions()
        while true do
            local line = prompt("Action IDs (space-separated non-negative integers, blank for none): ")
            if not line then return nil end
            local actions, valid = {}, true
            for token in line:gmatch("%S+") do
                local id = tonumber(token)
                if not token:match("^%d+$") or not id or id > 4294967295 then
                    valid = false
                    break
                end
                actions[#actions + 1] = id
            end
            if valid then return actions end
            print("Invalid action ID; use integers from 0 to 4294967295.")
        end
    end

    local function list()
        local entries = tree:walk()
        if #entries == 0 then print("No states.") end
        for i, entry in ipairs(entries) do
            print(string.format("%d: epoch %.17g  actions [%s]  maze %s...",
                i, entry.epoch, table.concat(entry.actions, ", "), entry.b64:sub(1, 16)))
        end
        return entries
    end

    local function select_entry()
        local entries = list()
        if #entries == 0 then return false end
        while true do
            local line = prompt("State number: ")
            if not line then return nil end
            local index = tonumber(line)
            if index and index == math.floor(index) and entries[index] then return entries[index] end
            print("Invalid state number.")
        end
    end

    print(menu)
    while true do
        local command = prompt("\nCommand (h for menu): ")
        if not command or command == "q" then break end
        if command == "h" then
            print(menu)
        elseif command == "1" then
            local args = prompt("Maze CLI arguments: ")
            if not args then break end
            local epoch
            while not epoch do
                local line = prompt("Epoch (blank for current time): ")
                if not line then break end
                epoch = line == "" and os.time() or tonumber(line)
                if not epoch or epoch ~= epoch or epoch == math.huge or epoch == -math.huge then
                    epoch = nil
                    print("Epoch must be a finite number.")
                end
            end
            if not epoch then break end
            local actions = read_actions()
            if not actions then break end
            local entry, result = tree:put_maze(args, epoch, actions)
            if entry then
                print("State " .. result .. ".")
            else
                print("Maze generation failed; check the CLI arguments.")
            end
        elseif command == "2" then
            list()
        elseif command == "3" or command == "4" or command == "5" then
            local entry = select_entry()
            if entry == nil then break end
            if entry then
                if command == "3" then
                    local text = M.decode(entry.b64)
                    if text then print(text) else print("Could not decode the maze.") end
                    print(string.format("Epoch: %.17g\nActions: [%s]\nBase64: %s",
                        entry.epoch, table.concat(entry.actions, ", "), entry.b64))
                elseif command == "4" then
                    local actions = read_actions()
                    if not actions then break end
                    if tree:update(entry.b64, entry.epoch, actions) then
                        print("State updated.")
                    else
                        print("State update failed.")
                    end
                elseif tree:remove(entry.b64, entry.epoch) then
                    print("State deleted.")
                else
                    print("State deletion failed.")
                end
            end
        else
            print("Unknown command. Enter h to print the menu.")
        end
    end
    tree:free()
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
