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
        static constexpr std::string_view COMMIT_SHA = "'b9a9c79'";

        static constexpr std::string_view TIMESTAMP = "2026-12-20T06:37:29";

        static constexpr std::string_view VERSION = "8.13.327";
    };
}

#endif // BUILDINFO_H

