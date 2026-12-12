// Simple C-wrapper style functions for making a shared-library file

#pragma once
#ifdef _WIN32
#define MAZE_API __declspec(dllexport)
#else
#define MAZE_API __attribute__((visibility("default")))
#endif

/// @file maze_builder_wrapper.h
/// @brief C-style interface for MazeBuilder

#ifdef __cplusplus
extern "C"
{
#endif

    /// @brief Returns a random integer in the range [low, high].
    MAZE_API int get_int(int low, int high) noexcept;
    /// @brief Returns a random float in the range [low, high].
    MAZE_API float get_float(float low, float high) noexcept;
    /// @brief Seeds the random number generator with the given seed.
    MAZE_API void seed(unsigned long long s) noexcept;

    /// @brief Activates a maze with the given arguments.
    /// @details args: CLI-style string, e.g. "--rows=10 --columns=10 --algo=dfs"
    MAZE_API bool activate_maze(const char *args) noexcept;

    /// @brief Finds the next matching integer value and returns its index offset.
    /// @param next_value The decoded base-36 value to find.
    /// @param starting_pos The inclusive starting index in the maze (default is 0).
    /// @return Number of indices from starting_pos to the match, or -1 if not found.
    MAZE_API int distance(int next_value, unsigned int starting_pos = 0) noexcept;

    /// @brief Frees a string allocated by the DLL.
    MAZE_API void free_str(char *s) noexcept;

    /// @brief Retrieves the maze as a CSV string.
    /// @details The returned string is allocated by the DLL and must be freed by calling free_str.
    MAZE_API char *retrieve_maze_as_csv_str() noexcept;

    MAZE_API void show_help() noexcept;
    MAZE_API void show_active_maze() noexcept;
    MAZE_API void show_version() noexcept;

#ifdef __cplusplus
}
#endif
