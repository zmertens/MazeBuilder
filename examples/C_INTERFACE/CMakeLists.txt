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

# Deploy shared dependencies next to each Windows runtime target.
if(WIN32)
    foreach(dependency MazeBuilder::MazeBuilder fmt::fmt)
        get_target_property(dependency_type ${dependency} TYPE)
        if(dependency_type STREQUAL "SHARED_LIBRARY")
            foreach(consumer test_c_interface maze_builder_wrapper)
                add_custom_command(TARGET ${consumer} POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "$<TARGET_FILE:${dependency}>"
                        "$<TARGET_FILE_DIR:${consumer}>"
                    VERBATIM)
            endforeach()
        endif()
    endforeach()
endif()
