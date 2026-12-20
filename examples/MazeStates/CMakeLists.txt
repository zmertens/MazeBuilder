message(STATUS "Building dynamic shared library")

# Loadable module: require "mazebuilder_{{version}}"
add_library(maze_builder_wrapper MODULE maze_builder_wrapper.cpp maze_state.cpp)
set_target_properties(maze_builder_wrapper PROPERTIES OUTPUT_NAME mazebuilder_${PROJECT_VERSION} PREFIX "" POSITION_INDEPENDENT_CODE ON)
target_compile_features(maze_builder_wrapper PRIVATE cxx_std_20)
target_link_libraries(maze_builder_wrapper PRIVATE MazeBuilder::MazeBuilder)

# Maze state tree (TreeMap-style BST) REPL and non-interactive checks
add_executable(test_maze_state_tree test_maze_state_tree.cpp maze_builder_wrapper.cpp maze_state.cpp)
target_compile_features(test_maze_state_tree PRIVATE cxx_std_20)
target_link_libraries(test_maze_state_tree PRIVATE MazeBuilder::MazeBuilder fmt::fmt)
if(MAZE_BUILDER_TESTS)
    add_test(NAME test_maze_state_tree COMMAND test_maze_state_tree --self-test)
endif()

# Deploy shared dependencies next to each Windows runtime target.
if(WIN32)
    foreach(dependency MazeBuilder::MazeBuilder fmt::fmt)
        get_target_property(dependency_type ${dependency} TYPE)
        if(dependency_type STREQUAL "SHARED_LIBRARY")
            foreach(consumer test_maze_state_tree maze_builder_wrapper)
                add_custom_command(TARGET ${consumer} POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "$<TARGET_FILE:${dependency}>"
                        "$<TARGET_FILE_DIR:${consumer}>"
                    VERBATIM)
            endforeach()
        endif()
    endforeach()
endif()
