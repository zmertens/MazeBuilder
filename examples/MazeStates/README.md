# C-style interface for a shared library

Build with `-DMAZE_BUILDER_EXAMPLES=ON` .

Targets:
- `maze_builder_wrapper`: loadable module `maze` (`maze.dll` / `maze.so`) exposing the maze state tree
- `test_maze_state_tree`: C++ console REPL; `--self-test` runs the C API checks
  (registered with CTest when `MAZE_BUILDER_TESTS` is on)

On Windows, shared MazeBuilder and fmt libraries are copied beside each target
when it is built.

## C++ REPL

From the repository root, build and run the example:

```powershell
cmake --build build-msvc --config Debug --target test_maze_state_tree
.\build-msvc\bin\MazeStates\Debug\test_maze_state_tree.exe
```

The menu creates, lists, reads/decodes, updates and deletes maze states. Select
states by their number in the in-order list. Creation accepts MazeBuilder CLI
arguments, a finite epoch (blank uses the current time), and space-separated
non-negative action IDs that fit in `size_t` (blank means no actions).

Choose **6** to import a JSON file or **7** to export one. Enter the file path
without surrounding quotes; spaces are supported. Import replaces the current
tree only after the complete file has been successfully loaded; invalid JSON or
file errors leave it unchanged. Export overwrites the chosen file with a
pretty-printed JSON array, including base64, epochs, actions and depths in
pre-order. Importing that export into an empty tree preserves its shape.

Enter **h** to show the menu, or **q** (or end-of-input) to exit. States remain in
memory only unless exported. Run `test_maze_state_tree.exe --self-test` for the
original non-interactive checks.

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

`scripts/require_maze_module.lua` contains LuaJIT FFI bindings (every result is copied
into Lua tables), a self-check, and a console REPL. The library defaults to `maze.dll`
or `maze.so` in `MAZE_MODULE_DIR`, else on the system search path.

From the repository root, launch the menu with the actual path to the built wrapper:

```powershell
luajit scripts\run_mazes.lua (Resolve-Path build-msvc\bin\MazeStates\Debug\mazebuilder_<version>.dll).Path
```

```lua
local states = require("scripts.require_maze_module")
states.load("/path/to/mazebuilder_wrapper")
local tree = states.new()                        -- freed by the Lua GC

local level = tree:put_maze("--rows=8 --columns=8 --seed=42 --base64", os.time(), { 1 })
tree:put(level.b64, os.time() + 30, { 4 })       -- same maze, solved 30s later
for _, s in ipairs(tree:history(level.b64)) do print(s.epoch, s.depth, #s.actions) end
print(states.decode(level.b64))
```

The REPL creates, lists, reads, updates and deletes states in memory; its menu
shows the available commands.
