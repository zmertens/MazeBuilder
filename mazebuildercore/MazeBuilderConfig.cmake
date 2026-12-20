include(CMakeFindDependencyMacro)
if(NOT EMSCRIPTEN)
    find_dependency(Threads)
endif()
find_dependency(fmt)

include("${CMAKE_CURRENT_LIST_DIR}/MazeBuilderLibrary.cmake")
