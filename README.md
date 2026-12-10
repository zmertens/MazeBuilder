# Maze Builder

Maze Builder is a maze generation library for representing mazes as 2d objects with game engines, text processors, and art.

This repository contains:

- **Core library**: reusable maze data structures, generation algorithms, and output pipelines as found in `include/MazeBuilder`
- **Examples**: The project contains a command-line program which can be built as a desktop executable, or as a WebAssemly module and ran with the included NodeJS script. The graphics app is called `Amazing`. Run `Amazing` and press *B* to rebuild mazes with cool shader effects.

## CLI Quick start

Printing out the help and version messages.

```shell
mazebuildercli v8.12.597 - 'b4fd0fc'

Converts mazes to terminal output and into simple data formats

Example: mazebuildercli -r 14 -c 10 -a binary_tree

Example: mazebuildercli --rows=5 --columns=6 --algo=dfs --output=obj --base64

Example: mazebuildercli -r 20 -c 15 -s 1 -o OBJ -a prims

Example: mazebuildercli --mask="X....\n.XXX.\n....X" --output=stdout

** Commands are case-sensitive! **

	-a, --algo         algorithm to apply to maze links
	                     [binary_tree, sidewinder, dfs, prims]
	-b, --base64       output maze as base64 encoded string (stdout, text, or obj)
	-c, --columns      columns [max: 100]
	-d, --distances    count cells with optional [start, end] inclusive
	                     example: '-d [0:10]'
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
- **`distance_grid` / `distances`**: distance and shortest-path annotation support
- **`mask` / `masked_grid`**: masked mazes driven by source strings or text files
- **`args` / `configurator`**: normalized CLI and JSON configuration handling
- **`runtime_app`**: the main application facade that parses input and produces output

Output routing is based on `--output`; file extensions select the formatting automatically.

### Function-call example

```cpp
using namespace mazes;

#include <format>

// 1. Set the arguments.
const std::string mask_src = "X....\n.XXX.\n.X...\n.XXX.\n....X";
const args::arg_map my_args_map{{args::MASK_WORD_STR, mask_src}};
args my_args;
my_args.set({my_args_map});

// 2. Construct the grid.
masked_grid my_grid(mask::from_string(my_args.get(args::MASK_WORD_STR).value()));

// 3. Link the cells.
randomizer rng;
rng.seed(42);
if (!lab::binary_tree(my_grid.operations(), rng))
{
  throw std::runtime_error("Mask contains no open cells");
}

// 4. Stringify and print the text
std::println(string_utils::stringify_grid(my_grid));
```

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

**With distances (masked grids index linkable cells, skipping blocked cells):**
```sh
mazebuildercli -m mask1.txt -d -o output2.jpg --seed=1
```

![mask output distances](scripts/mask_output_distances.jpg)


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

Array-style JSON files can be used to store multiple configurations. This is covered by the parser tests in `tests/test_args_can_parse.cpp`.

```json
[
  { "rows": 10, "columns": 10, "algo": "dfs", "output": "maze1.txt" },
  { "rows": 20, "columns": 12, "algo": "sidewinder", "output": "maze2.txt" }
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

## Example applications

| Executable | Location | Purpose |
|---|---|---|
| `amazing` | `examples/Amazing` | 2D maze visualization |
| `mazebuildercli` | `examples/CLI` | Command-line maze generation |

## Build and test

[CMake](https://cmake.org) is used for project configuration.

### CMake options

| CMake Option | Default | Description |
|--------------|---------|-------------|
| `MAZE_BUILDER_EXAMPLES` | `OFF` | Build the example applications |
| `MAZE_BUILDER_COVERAGE` | `OFF` | Enable coverage flags and add the run_cppcheck target |
| `MAZE_BUILDER_TESTS` | `OFF` | Build tests with Catch2 |
| `MAZE_BUILDER_DOCS` | `OFF` | Build Doxygen documentation |
| `MAZE_BUILDER_MEMCHECK` | `OFF` | Enable Valgrind / Memcheck support |
| `MAZE_BUILDER_WARNINGS_AS_ERRORS` | `OFF` | Treat GCC/Clang (`-Wall -Wextra -Wpedantic`) and MSVC (`/W4`) warnings as errors |
| `MAZE_BUILDER_SANITIZE` | `OFF` | Build with AddressSanitizer and UndefinedBehaviorSanitizer (GCC/Clang) |

### Build commands

Using presets with [Ninja](https://ninja-build.org/):

```sh
cmake --preset ninja-examples
```

Build:

```sh
cmake --build build-ninja --config Release
```

By default, both a shared and static library are produced.

| Platform | static lib | shared lib |
| -------- | ---------- | ---------- |
| Windows | `mazebuildercore_static.lib` | `mazebuildercore_shared.dll` |
| Linux | `libmazebuildercore_static.a` | `libmazebuildercore_shared.so` |
| MacOS | `libmazebuildercore_static.a` | `libmazebuildercore_shared.dylib` |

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
- **Test Lua bindings**: `basic_maze_output.lua` , `require_module.lua`

`make_icon.rb` is especially useful as a compact reference implementation: it mirrors concepts such as cells, grids, distances, masked grids, and several maze algorithms.

![Icon](scripts/sample_icon.bmp)

## Other Learning Resources

- [Mazes for Programmers Book](https://www.jamisbuck.org/mazes/)
- [codebox maze generator](https://codebox.net/pages/maze-generator/online)
