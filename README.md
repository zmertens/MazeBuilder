# Maze Builder

Maze Builder is a maze generation library with random number generation (seeds). It is used for converting mazes into visualizable 2D or 3D objects (see output formats in [CLI Quick Start](#cli-quick-start)). The objects can be imported into game engines, image and text processors, and art.

## CLI Quick Start

Here is a help message from the included command-line interface (CLI) program `mazebuildercli`:

```shell
mazebuildercli v8.13.0 - 'f6be5ba'

Converts mazes to terminal output and into simple data formats

Example: mazebuildercli -r 14 -c 10 -a binary_tree

Example: mazebuildercli --rows=5 --columns=6 --algo=dfs --output=obj --base64

Example: mazebuildercli -r 20 -c 15 -s 1 -o OBJ -a prims

Example: mazebuildercli --mask="X....\n.XXX.\n....X" --output=stdout

** Commands are case-sensitive! **

	-a, --algo         algorithm to apply to maze links
	                     [binary_tree, sidewinder, dfs, prims]
	-b, --base64       encode output as base64 (files use the .base64 extension)
	                     bare png, jpg, jpeg, or bmp selects Base64 image on stdout
	-c, --columns      columns [max: 100]
	-d, --distances    count cells with optional [start, end] inclusive
	                     example: '-d [0:10]' or '-d[1:]'
	-h, --help         display this help message
	-j, --json         run with arguments in JSON format
	-l, --levels       levels [max: 100]
	-m, --mask         load mask from text file or inline string
	-s, --seed         seed for the number generator
	-r, --rows         rows [max: 100]
	-o, --output       output format [jpg, jpeg, bmp, text, txt, png, json, obj, stdout]
	-v, --version      display program version
```

## What the library provides

The library is organized around a few core concepts:

- **`cell`**: a 2D represented cell with links to neighboring cells
- **`lab`**: helper operations for linking and unlinking cells with algorithms
- **`grid` / `grid_interface`**: the main expression point for maze contents and background coloring
- **`grid_operations`**: getters/setters for properties like dimensions, face, verticies, cells, grids, and strings
- **`json_helper`**: JSON serialization and deserialization support
- **`distance_grid` / `distances`**: distance and shortest-path annotation support
- **`mask` / `masked_grid`**: masked mazes driven by source strings or text files
- **`args` / `configurator`**: normalized CLI and JSON configuration handling
- **`randomizer`**: a seeded random number generator for reproducible mazes
- **`runtime_app`**: the main application facade that parses input and produces output

Output routing is based on `--output`; file extensions select the formatting automatically.
Without `--base64`, successful file writes print the filename and status instead of
the maze contents. Use a bare format such as `-o text` or `-o obj` to print the
contents to stdout.
With `--base64`, the selected output is encoded after formatting. For example,
`-o out.png -b` writes the Base64-encoded PNG bytes to `out.base64`, while
`-o out.txt -b` writes encoded maze text to `out.base64`. The original file is
not written. For stdout, use `-o png -b` (also `jpg`, `jpeg`, or `bmp`) to
encode image bytes, or use `-o text -b` or `-o obj -b` to encode text or OBJ.
Image format keywords are case-insensitive; without `-b`, use a filename such
as `out.png` to write an image.
For multiple levels, image output contains all levels in one image, tiled
left to right in rows of up to the maze's column count. Single-level image
dimensions and filenames are unchanged.
OBJ output stacks the maze levels along the positive Y axis, with each level
one wall-height above the previous one.

### Masked maze details

Masked mazes allow you to customize mazes with specific shapes or patterns by using a binary strings with `X` and `.` where `X` represents blocked cells and any dot character represents  an available cell to be linked. The maze generation algorithms will only operate on the available cells, while the blocked cells remain unchanged.

**mask1.txt**
```text
XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
X............................XXX
X..XXXX..XXXX..X..........X..XXX
X..X.......X...X..........X..XXX
X..X.......X...X..........X..XXX
X..XXXX..XXXX..X.............XXX
X..............X........X....XXX
XXXXXX.........X.............XXX
X..............X.....XX......XXX
X..XXXX..XXXX..X.............XXX
X..X.......X...X.............XXX
X..X.......X...X.............XXX
X..XXXX..XXXX.......XX.......XXX
X..............X.............XXX
XXXXXXXXXXXXXXXX.............XXX
```

**Generates a masked maze:**
```sh
mazebuildercli -m mask1.txt -o output.jpg --seed=1
```

![mask output](scripts/mask_output.jpg)

**With distances:**

```sh
mazebuildercli -m mask1.txt -d [0:-1] -o output2.jpg --seed=1
```

![mask output distances](scripts/mask_output_distances.jpg)

Masked grids index linkable cells, skipping blocked cells, so the given parameters `[0:-1]` apply only to the linkable cells (where 0 is the first and -1 refers to the last linkable cell in the grid).

## JSON input

The argument parser supports both object-style JSON and array-style JSON files.

Single-object JSON can describe one maze request:

```json
{
  "rows": 3,
  "columns": 5,
  "seed": 2,
  "algo": "dfs",
  "distances": true
}
```

Example usage:

```sh
mazebuildercli -j in.json -o 3x5_with_distances.json
```

Array-style JSON files can be used to store multiple configurations.

```json
[
    { "rows": 10, "columns": 10, "algo": "dfs", "output": "maze1.txt" },
    { "rows": 20, "columns": 11, "algo": "sidewinder", "output": "maze2.jpg", "seed": 42 },
    { "rows": 30, "columns": 12, "algo": "prims", "output": "maze3.png", "distances": true },
    { "rows": 40, "columns": 13, "algo": "binary_tree", "output": "maze4.obj" }
]
```

## C++ API

The simplest integration point is `mazes::runtime_app`, which accepts a string and returns a string:

```cpp
#include <MazeBuilder/runtime_app.h>
#include <string_view>

std::string_view maze(std::string_view arguments) noexcept
{
    if (const auto app = mazes::runtime_app::instance())
    {
        return app->apply(arguments);
    }
    return {};
}
```

This same runtime facade is used by the CLI and example applications.

## Lua integration

The [maze state tree](examples/MazeStates/README.md) exposes a C-style API to
LuaJIT through [`scripts/require_maze_module.lua`](scripts/require_maze_module.lua).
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
states.load([[build-msvc\bin\MazeStates\Debug\mazebuilder_8.13.213.dll]])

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
luajit scripts\run_mazes.lua (Resolve-Path build-msvc\bin\MazeStates\Debug\mazebuilder_8.13.213.dll).Path
```

The REPL creates, lists, reads, updates and deletes in-memory maze states.
The module also provides example difficulty and scoring functions based on
state history.

## Example applications

| Executable | Location | Purpose |
|---|---|---|
| `amazing` | `examples/Amazing` | 2D maze visualization |
| `test_maze_state_tree` | `examples/MazeStates` | checks the C interface (maze state tree) used by Lua |
| `mazebuildercli` | `examples/CLI` | Command-line maze generation |

## Build and test

[CMake](https://cmake.org) is used for project configuration.

### CMake options

| CMake Option | Default | Description |
|--------------|---------|-------------|
| `MAZE_BUILDER_EXAMPLES` | `OFF` | Build the example applications |
| `MAZE_BUILDER_COVERAGE` | `OFF` | Enable coverage flags and add the run_cppcheck target |
| `MAZE_BUILDER_TESTS` | `OFF` | Build tests (Catch2) |
| `MAZE_BUILDER_DOCS` | `OFF` | Build Doxygen documentation |
| `MAZE_BUILDER_MEMCHECK` | `OFF` | Enable Valgrind / Memcheck support |
| `MAZE_BUILDER_WARNINGS_AS_ERRORS` | `OFF` | Treat GCC/Clang (`-Wall -Wextra -Wpedantic`) and MSVC (`/W4`) warnings as errors |
| `MAZE_BUILDER_SANITIZE` | `OFF` | Build with AddressSanitizer and UndefinedBehaviorSanitizer (GCC/Clang) |
| `MAZE_BUILDER_BUILD_SHARED` | `OFF` | Link the default MazeBuilder target to the shared library instead of the static library |

`MAZE_BUILDER_WITH_THREADS` is an internal CMake setting, automatically forced
`OFF` for Emscripten and `ON` for other platforms. Native builds define the
`MAZE_BUILDER_WITH_THREADS` compiler macro and link the thread dependency through
the core target. Emscripten builds leave the macro undefined and deliver logger
messages synchronously, without compiling a logging worker thread.

### Build commands

Using presets with [Ninja](https://ninja-build.org/):

```sh
cmake --preset ninja-examples
```

Build:

```sh
cmake --build build-ninja --config Release
```

By default, the static library is built.

| Platform | static lib | shared lib |
| -------- | ---------- | ---------- |
| Windows | `mazebuildercore_static.lib` | `mazebuildercore_shared.dll` and import library `mazebuildercore_shared.lib` |
| Linux | `libmazebuildercore_static.a` | `libmazebuildercore_shared.so` |
| MacOS | `libmazebuildercore_static.a` | `libmazebuildercore_shared.dylib` |

On Windows, executables using the shared library need `mazebuildercore_shared.dll` beside the executable or in `PATH` at runtime.

### Testing

Configure for tests:

```sh
cmake -S . -B build-tests -DMAZE_BUILDER_TESTS:BOOL=ON
```

Run:

```sh
ctest --test-dir build-tests --verbose -C Debug
```

### WebAssembly Builds

Configure the CLI program for WebAssembly with [Emscripten](https://emscripten.org/):

```sh
cmake -S . -B build-web -DCMAKE_TOOLCHAIN_FILE:FILEPATH=${EMSDK_ROOT}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake
```

## Scripts

Scripts are documented in `scripts/README.md`, and mainly fall into these groups:

- **Asset conversion**: `from_png_to_bmp.py`, `invert_image_colors.py`
- **Local web serving**: `secure_http_server.py`
- **Make an icon**: `make_icon.rb`
- **Test the CLI**: `test_cli.js`
- **LuaJIT bindings and console REPL**: `require_maze_module.lua`, `run_mazes.lua`

`make_icon.rb` is especially useful as a compact reference implementation: it mirrors concepts such as cells, grids, distances, masked grids, and several maze algorithms.

![Icon](scripts/sample_icon.bmp)

## Other Learning Resources

- [Mazes for Programmers Book](https://www.jamisbuck.org/mazes/)
- [codebox maze generator](https://codebox.net/pages/maze-generator/online)
