# Lua integration

The [maze state tree](../examples/MazeStates/README.md) exposes a C-style API to
LuaJIT through [`scripts/require_maze_module.lua`](../scripts/require_maze_module.lua).
It stores states keyed by Base64 maze and epoch, with game-defined action IDs.
The Lua wrapper provides insertion, lookup, removal, ordered traversal, history
and JSON save/load. Results are copied into Lua tables, and Lua's garbage
collector releases the native tree; `tree:free()` can release it sooner.

Build the `maze_builder_wrapper` target with `MAZE_BUILDER_EXAMPLES=ON`. The
result is named `mazebuilder_<version>.dll` on Windows or
`mazebuilder_<version>.so` on Linux. Use `states.load` with its actual path;
the default lookup expects `maze.dll` or `maze.so`. Shared dependencies must
also be available to the system loader.

From the repository root, for example:

```lua
local states = require("scripts.require_maze_module")
states.load([[build-msvc\bin\MazeStates\Debug\mazebuilder_<version>.dll]])

local tree = states.new()
local state = assert(tree:put_maze("--rows=8 --columns=8 --seed=42 --base64", os.time(), {1}))
assert(tree:put(state.b64, state.epoch + 30, {4}))
for _, entry in ipairs(tree:history(state.b64)) do
    print(entry.epoch, entry.depth, #entry.actions)
end
local saved = tree:to_json(2)
print(states.decode(state.b64))
```

Replace the version and build configuration in the path with those produced by
your build. To launch the console menu from the repository root, pass the
library path explicitly:

```powershell
luajit scripts\run_mazes.lua (Resolve-Path build-msvc\bin\MazeStates\Debug\mazebuilder_<version>.dll).Path
```

The REPL creates, lists, reads, updates and deletes in-memory maze states.
The module also provides example difficulty and scoring functions based on
state history.
