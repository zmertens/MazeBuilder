#ifndef BUILDINFO_H
#define BUILDINFO_H

#include <string_view>

/// @file buildinfo.h
/// @brief Build information for the maze generation library
/// @namespace mazes
namespace mazes
{
    /// @brief Build information for the maze generation library
    struct buildinfo
    {
        static constexpr std::string_view COMMIT_SHA = "'fd91fba'";

        static constexpr std::string_view TIMESTAMP = "2026-12-10T08:04:07";

        static constexpr std::string_view VERSION = "8.12.796";
    };
}

#endif // BUILDINFO_H
