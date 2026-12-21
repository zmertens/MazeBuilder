cmake_minimum_required(VERSION 3.11...4.5)

# Generators using Ninja can tell if the build files are generated as a side effect of running the command, which can help avoid unnecessary rebuilds.
cmake_policy(SET CMP0058 NEW)
# Prefers to use GLVND (OpenGL Vendor Neutral Dispatch) libraries for OpenGL.
cmake_policy(SET CMP0072 NEW)

set(MAZE_BUILDER_VERSION 8.13.329)

project(MazeBuilder VERSION ${MAZE_BUILDER_VERSION} LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(MAZE_BUILDER_CORE_LIB "mazebuildercore")
set(MAZE_DEBUG_DEF "MAZE_DEBUG")

option(MAZE_BUILDER_DOCS "Build ${PROJECT_NAME} documentation" OFF)
option(MAZE_BUILDER_TESTS "Build ${PROJECT_NAME} with tests" OFF)
option(MAZE_BUILDER_COVERAGE "Build ${PROJECT_NAME} with code coverage" OFF)
option(MAZE_BUILDER_MEMCHECK "Build ${PROJECT_NAME} with memory analysis" OFF)
option(MAZE_BUILDER_EXAMPLES "Build ${PROJECT_NAME} examples" OFF)
option(MAZE_BUILDER_WARNINGS_AS_ERRORS "Treat compiler warnings in ${PROJECT_NAME} targets as errors" OFF)
option(MAZE_BUILDER_SANITIZE "Build ${PROJECT_NAME} with AddressSanitizer and UndefinedBehaviorSanitizer (GCC/Clang)" OFF)
option(MAZE_BUILDER_BUILD_SHARED "Make MazeBuilder::MazeBuilder the shared library (default: static)" OFF)

if(EMSCRIPTEN)
    set(MAZE_BUILDER_WITH_THREADS OFF CACHE INTERNAL "Platform supports MazeBuilder threads" FORCE)
else()
    set(MAZE_BUILDER_WITH_THREADS ON CACHE INTERNAL "Platform supports MazeBuilder threads" FORCE)
    find_package(Threads REQUIRED)
endif()

include(NoInSourceBuilds)
include(CompilerWarnings)

if(MAZE_BUILDER_SANITIZE)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(STATUS "Building ${PROJECT_NAME} with ASan and UBSan")
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
        add_link_options(-fsanitize=address,undefined)
    else()
        message(WARNING "MAZE_BUILDER_SANITIZE is only supported with GCC or Clang")
    endif()
endif()

add_subdirectory(${MAZE_BUILDER_CORE_LIB})
if(MAZE_BUILDER_DOCS)
    add_subdirectory(docs)
endif()
if(MAZE_BUILDER_TESTS)
    # Must be in the top-level directory so ctest finds the tests from the build root
    enable_testing()
    add_subdirectory(tests)
endif()
if(MAZE_BUILDER_EXAMPLES)
    add_subdirectory(examples bin)
endif()

# Keep last: CPack must see every install() rule
include(Packaging)
