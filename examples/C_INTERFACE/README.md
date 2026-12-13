# C-style interface for a shared library

Build with `-DMAZE_BUILDER_EXAMPLES=ON` .

Targets:
- `test_c_interface`: wraps user arguments and sends to the `maze` function
- `maze_builder_wrapper`: loadable module (DLL file on Windows)

On Windows, shared MazeBuilder and fmt libraries are copied beside each target
when it is built.

```lua
local ffi = require("ffi")
ffi.cdef[[
  char *maze(const char *args);
  void  maze_free(char *s);
]]

-- ffi.load("maze") finds maze.dll / libmaze.so
local lib = ffi.load("maze")

local function maze(args)
  local p = lib.maze(args)
  if p == nil then return nil, "maze failed" end
  local s = ffi.string(p)
  lib.maze_free(p)
  return s
end

print(maze("--rows=10 --columns=10 --algo=dfs"))
```
