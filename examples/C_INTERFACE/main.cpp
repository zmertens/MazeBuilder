// Example integration of MazeBuilder with a C interface
// 'test_c_interface' is a simple maze generator with RNG support
// Provides data transformation with an internal JSON handler

#include "maze_builder_wrapper.h"

#include <cstdio>
#include <cstdlib>
#include <string>

int main(const int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: %s maze(<args>...)\n", argv[0]);
        return EXIT_FAILURE;
    }

    std::string joined;
    for (int i = 1; i < argc; ++i)
    {
        if (i > 1)
        {
            joined += ' ';
        }
        joined += argv[i];
    }

    if (const auto result{activate_maze(joined.c_str())}; !result)
    {
        std::fprintf(stderr, "maze execution failed\n");
        return EXIT_FAILURE;
    }

    if (auto* csv{retrieve_maze_as_csv_str()})
    {
        std::printf("%s\n", csv);
        free_str(csv);
    }

    return EXIT_SUCCESS;
}
