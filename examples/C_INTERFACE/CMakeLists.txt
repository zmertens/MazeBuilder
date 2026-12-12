message(STATUS "Building dynamic shared library")

# Loadable module: require "maze"
add_library(maze_builder_wrapper MODULE maze_builder_wrapper.cpp)
set_target_properties(maze_builder_wrapper PROPERTIES OUTPUT_NAME maze PREFIX "" POSITION_INDEPENDENT_CODE ON)
target_compile_features(maze_builder_wrapper PRIVATE cxx_std_20)
target_link_libraries(maze_builder_wrapper PRIVATE MazeBuilder::MazeBuilder)

# Standalone interpreter with "maze" preregistered
add_executable(test_c_interface main.cpp maze_builder_wrapper.cpp)
target_compile_features(test_c_interface PRIVATE cxx_std_20)
target_link_libraries(test_c_interface PRIVATE MazeBuilder::MazeBuilder)

# On Windows, copy the MazeBuilder shared libraries next to the executable
if (WIN32 AND BUILD_SHARED_LIBS)
    add_custom_command(
            TARGET test_c_interface POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy
            $<TARGET_FILE:MazeBuilder::MazeBuilder>
            $<TARGET_FILE_DIR:test_c_interface>
            VERBATIM)
endif ()
