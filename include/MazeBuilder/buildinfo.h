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
        static constexpr std::string_view COMMIT_SHA = "'ae19540'";

        static constexpr std::string_view TIMESTAMP = "2026-12-13T09:13:37";

        static constexpr std::string_view VERSION = "8.13.213";
    };
}

#endif // BUILDINFO_H

