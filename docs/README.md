# Docs

| Page | Contents |
|---|---|
| [Lua integration](lua.md) | Building the maze state tree module and using it from LuaJIT |
| [Maze state tree](../examples/MazeStates/README.md) | C interface, REPL and BST design |
| [Scripts](../scripts/README.md) | Asset conversion, web serving and CLI test helpers |
| [Project README](../README.md) | CLI, library overview, API entry point, build options |

## API reference

The HTML API reference is generated from the public headers with Doxygen.
It depends on `doxygen` and `graphviz`.

Generate it from the root directory with CMake:
`cmake -S . -B build-docs -DMAZE_BUILDER_DOCS:BOOL=1 && cmake --build build-docs`

The result is written to `build-docs/docs/html`. The published copy is at
<https://zmertens.github.io/mazebuilder.github.io/index.html>.
