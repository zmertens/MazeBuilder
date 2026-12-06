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
        static constexpr std::string_view COMMIT_SHA = "'ac5b7e7'";

        static constexpr std::string_view TIMESTAMP = "2026-12-06T14:49:52";

        static constexpr std::string_view VERSION = "8.12.481";
    };
}

#endif // BUILDINFO_H
