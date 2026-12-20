-- Launch the maze state console REPL from any working directory.

local script_dir = arg[0]:match("^(.*[/\\])") or ""
package.path = script_dir .. "?.lua;" .. package.path
local states = require("require_maze_module")
if arg[1] then states.load(arg[1]) end
states.run_repl()
