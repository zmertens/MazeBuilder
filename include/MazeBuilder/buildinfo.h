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
        static constexpr std::string_view COMMIT_SHA = "'04d625f'";

        static constexpr std::string_view TIMESTAMP = "2026-12-11T07:22:13";

        static constexpr std::string_view VERSION = "8.12.803";
    };
}

#endif // BUILDINFO_H

