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
        static constexpr std::string_view COMMIT_SHA = "'b4fd0fc'";

        static constexpr std::string_view TIMESTAMP = "2026-12-06T15:24:59";

        static constexpr std::string_view VERSION = "8.12.597";
    };
}

#endif // BUILDINFO_H

