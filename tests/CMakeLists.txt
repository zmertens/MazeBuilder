
find_package(Catch2 3 QUIET)
if (CATCH2_FOUND)

    message(INFO ": Using Catch2 via find_package")
endif ()

if (NOT CATCH2_FOUND)

    set(CATCH2_GIT_URL https://github.com/catchorg/Catch2.git)
    message(INFO ": Getting Catch2 from ${CATCH2_GIT_URL}")
    include(FetchGitRepo)
    FetchGitRepo(Catch2 ${CATCH2_GIT_URL} v3.8.0)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif ()

find_package(Threads REQUIRED)

message(INFO ": Building tests")

set(MAZE_BUILDER_TESTS_EXE "mazebuildertests")

file(GLOB TEST_FILES ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp)

# These tests can use the Catch2-provided main
add_executable(${MAZE_BUILDER_TESTS_EXE} ${TEST_FILES})
add_test(NAME RUN_MAZE_TESTS COMMAND ${MAZE_BUILDER_TESTS_EXE}
        --reporter console
        --reporter XML::out=${CMAKE_BINARY_DIR}/test-results.xml
        --durations yes
        --order lex
        -s)
target_compile_features(${MAZE_BUILDER_TESTS_EXE} PRIVATE cxx_std_20)
maze_builder_enable_warnings(${MAZE_BUILDER_TESTS_EXE})
target_compile_definitions(${MAZE_BUILDER_TESTS_EXE} PRIVATE "$<$<CONFIG:Release>:MAZE_BENCHMARK>")
target_link_libraries(${MAZE_BUILDER_TESTS_EXE} PRIVATE ${MAZE_BUILDER_CORE_LIB}_static Catch2::Catch2WithMain fmt::fmt Threads::Threads)
target_include_directories(${MAZE_BUILDER_TESTS_EXE} PRIVATE $<INSTALL_INTERFACE:include> $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>)
target_include_directories(${MAZE_BUILDER_TESTS_EXE} PRIVATE $<INSTALL_INTERFACE:deps> $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/deps>)

add_custom_command(TARGET ${MAZE_BUILDER_TESTS_EXE} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/array.json"
        "$<TARGET_FILE_DIR:${MAZE_BUILDER_TESTS_EXE}>/array.json"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/maze.json"
        "$<TARGET_FILE_DIR:${MAZE_BUILDER_TESTS_EXE}>/maze.json"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/mask.txt"
        "$<TARGET_FILE_DIR:${MAZE_BUILDER_TESTS_EXE}>/mask.txt"
)

if (MAZE_BUILDER_MEMCHECK)

    message(INFO ": Applying memcheck to target ${MAZE_BUILDER_TESTS_EXE}")
    include(Valgrind)
    AddValgrind(${MAZE_BUILDER_TESTS_EXE})
    include(Memcheck)
    AddMemcheck(${MAZE_BUILDER_TESTS_EXE})

    target_link_options(${MAZE_BUILDER_TESTS_EXE} PRIVATE "$<$<CONFIG:Debug>:-g>")
endif ()

