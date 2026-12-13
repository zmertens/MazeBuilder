# C-style interface for a shared library

Build with `-DMAZE_BUILDER_EXAMPLES=ON` .

Targets:
- `maze_builder_wrapper`: loadable module `maze` (`maze.dll` / `maze.so`) exposing the maze state tree
- `test_maze_state_tree`: checks the C API (registered with CTest when `MAZE_BUILDER_TESTS` is on)

On Windows, shared MazeBuilder and fmt libraries are copied beside each target
when it is built.

## Maze state tree (TreeMap-style BST)

`maze_state.h` / `maze_state.cpp` implement a binary search tree of maze states keyed by
`(base64 maze, epoch)`, exposed through the `mb_tree_*` / `mb_state_*` functions in
`maze_builder_wrapper.h`. Games use it to keep a hierarchy of maze states over time and derive
difficulty and scoring from them.

- **Ordering**: `base64_traits` (a `std::char_traits<char>` specialization) compares by base64
  alphabet index (`A-Z < a-z < 0-9 < + < /`, `=` padding first; URL-safe `-`/`_` equal `+`/`/`),
  then by epoch. Use `mb_state_compare` to sort the same way in Lua.
- **Operations**: `put` (insert or replace actions), `update`, `remove`, `get`,
  `first`/`last`, `lower`/`floor`/`ceiling`/`higher`, `successor`/`predecessor`,
  `poll_first`/`poll_last`, `range` (subMap), and in-/pre-/post-order `walk` with node depth.
- **Maze Builder**: `mb_tree_put_maze` runs CLI-style args and stores the base64 maze;
  `mb_state_decode` turns a state back into maze text.
- **JSON**: `mb_tree_to_json` / `mb_tree_from_json` use `mazes::json_helper`. States are written
  in pre-order, so loading rebuilds the same tree shape.
- **Memory**: the tree handle is the only owned resource; wrap it with `ffi.gc(h, mb_tree_free)`.
  Everything else is written into caller buffers or returned as a borrowed `mb_state_view`
  that is valid until the next mutating call.

Ownership: each node owns its children through unique_ptr;
parent is a plain pointer, because a unique_ptr parent (as in your sketch) would double-own nodes.

- The tree is unbalanced (CLRS), so many epochs for one maze form a list; all algorithms are
  iterative, so deep trees cannot overflow the stack.

## Lua

`scripts/require_module.lua` holds all Lua code: the LuaJIT FFI bindings (every result is copied
into Lua tables), a self-check, and a LÖVE2D example (levels, hints, scoring, navigation,
save/load). The library is loaded from `MAZE_MODULE_DIR`, else from the system search path.

```sh
MAZE_MODULE_DIR=path/to/build/bin/C_INTERFACE/Release luajit scripts/require_module.lua
```

```lua
local states = require("require_module")         -- or states.load("/path/to/maze.dll")
local tree = states.new()                        -- freed by the Lua GC

local level = tree:put_maze("--rows=8 --columns=8 --seed=42 --base64", os.time(), { 1 })
tree:put(level.b64, os.time() + 30, { 4 })       -- same maze, solved 30s later
for _, s in ipairs(tree:history(level.b64)) do print(s.epoch, s.depth, #s.actions) end
print(states.decode(level.b64))
```

For the LÖVE example, use a `main.lua` containing `require("require_module").run_love_example()`.
