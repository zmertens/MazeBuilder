# Applies a strict warning set to a MazeBuilder target (MSVC already sets /W4;/WX in mazebuildercore).
function(maze_builder_enable_warnings target)
    target_compile_options(${target} PRIVATE
        "$<$<OR:$<CXX_COMPILER_ID:AppleClang>,$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:GNU>>:-Wall;-Wextra;-Wpedantic>")
    if(MAZE_BUILDER_WARNINGS_AS_ERRORS)
        target_compile_options(${target} PRIVATE
            "$<$<OR:$<CXX_COMPILER_ID:AppleClang>,$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:GNU>>:-Werror>")
    endif()
endfunction()
