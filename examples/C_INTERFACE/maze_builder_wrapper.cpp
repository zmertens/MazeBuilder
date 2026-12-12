// Simple C-wrapper style functions for making a Lua binding

#include "maze_builder_wrapper.h"

#include <algorithm>
#include <MazeBuilder/bytes.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/runtime_app.h>

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace
{
    mazes::randomizer rng{};

    using cell_variant = std::variant<int, std::string>;
    std::vector<cell_variant> active_maze{};

    bool requests_base64_output(const std::string_view args)
    {
        std::istringstream input{std::string{args}};
        std::string token;
        while (input >> std::quoted(token))
        {
            if (token == "-b" || token == "--base64" || token.starts_with("--base64=") ||
                token.starts_with("-b="))
            {
                return true;
            }
            if (token == "--output" || token == "-o")
            {
                if (!(input >> std::quoted(token)))
                {
                    return false;
                }
            }

            if (const auto equals = token.find('='); equals != std::string::npos)
            {
                const auto option = std::string_view{token}.substr(0, equals);
                if (option == "--output" || option == "-o")
                {
                    token.erase(0, equals + 1);
                }
                else
                {
                    continue;
                }
            }

            if (token.size() == 3 && std::tolower(static_cast<unsigned char>(token[0])) == 'b' &&
                std::tolower(static_cast<unsigned char>(token[1])) == '6' &&
                std::tolower(static_cast<unsigned char>(token[2])) == '4')
            {
                return true;
            }
        }
        return false;
    }

    bool decode_base36(const std::string_view token, int& value)
    {
        std::uint64_t checked_value{0};
        for (const char ch : token)
        {
            unsigned int digit{};
            if (ch >= '0' && ch <= '9')
            {
                digit = static_cast<unsigned int>(ch - '0');
            }
            else if (ch >= 'A' && ch <= 'Z')
            {
                digit = static_cast<unsigned int>(ch - 'A' + 10);
            }
            else if (ch >= 'a' && ch <= 'z')
            {
                digit = static_cast<unsigned int>(ch - 'a' + 10);
            }
            else
            {
                return false;
            }

            if (checked_value > (static_cast<std::uint64_t>(std::numeric_limits<int>::max()) - digit) / 36)
            {
                return false;
            }
            checked_value = checked_value * 36 + digit;
        }

        value = static_cast<int>(mazes::bytes::from_base36_str(token));
        return true;
    }

    void populate_active_maze(const std::string_view output, const bool encoded)
    {
        active_maze.clear();
        if (encoded)
        {
            active_maze.emplace_back(std::string{output});
            return;
        }

        auto itr = output.begin();
        const auto end = output.end();
        while (itr != end)
        {
            if (!std::isalnum(static_cast<unsigned char>(*itr)))
            {
                ++itr;
                continue;
            }

            const auto token_end = std::ranges::find_if_not(itr, end, [](const char ch)
            {
                return std::isalnum(static_cast<unsigned char>(ch));
            });
            const std::string_view token{&*itr, static_cast<std::size_t>(std::distance(itr, token_end))};
            int value{};
            if (decode_base36(token, value))
            {
                active_maze.emplace_back(value);
            }
            else
            {
                active_maze.emplace_back(std::string{token});
            }
            itr = token_end;
        }
        if (active_maze.empty() && !output.empty())
        {
            active_maze.emplace_back(std::string{output});
        }
    }

    auto maze_apply_wrapper = [](const auto args) -> std::string_view
    {
        if (!args)
        {
            return {};
        }

        if (const auto app = mazes::runtime_app::instance(); !app)
        {
            return {};
        }
        else
        {
            return app->apply(args);
        }
    };
}

int get_int(const int low, const int high) noexcept
{
    return rng.get_int(low, high);
}

float get_float(const float low, const float high) noexcept
{
    return rng.get_float(low, high);
}

void seed(const unsigned long long s) noexcept
{
    rng.seed(s);
}

bool activate_maze(const char* args) noexcept
{
    if (!args)
    {
        active_maze.clear();
        return false;
    }

    try
    {
        active_maze.clear();
        const auto output = maze_apply_wrapper(args);
        if (output.empty())
        {
            return false;
        }
        populate_active_maze(output, requests_base64_output(args));
        return !active_maze.empty();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << std::endl;
        active_maze.clear();
    }
    return false;
}

int distance(const int next_value, const unsigned int starting_pos) noexcept
{
    if (starting_pos >= active_maze.size())
    {
        return -1;
    }

    const auto start = active_maze.begin() + starting_pos;
    const auto found = std::ranges::find_if(start, active_maze.end(), [next_value](const cell_variant& cell)
    {
        const auto* value = std::get_if<int>(&cell);
        return value && *value == next_value;
    });
    if (found == active_maze.end())
    {
        return -1;
    }

    const auto offset = std::distance(start, found);
    return offset <= std::numeric_limits<int>::max() ? static_cast<int>(offset) : -1;
}

void free_str(char* s) noexcept { std::free(s); }

char* retrieve_maze_as_csv_str() noexcept
{
    try
    {
        if (active_maze.empty())
        {
            return nullptr;
        }

        std::string csv{};
        std::size_t col_count{0u};

        constexpr auto DEFAULT_COLS{10u};
        for (std::size_t i = 0; i < active_maze.size(); ++i)
        {
            std::visit([&csv](const auto& value)
            {
                using value_type = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<value_type, std::string>)
                {
                    csv += value;
                }
                else
                {
                    csv += std::to_string(value);
                }
            }, active_maze[i]);
            ++col_count;
            if (col_count >= DEFAULT_COLS)
            {
                csv += "\n";
                col_count = 0u;
            }
            else if (i + 1 < active_maze.size())
            {
                csv += ",";
            }
        }

        const auto size = csv.size();
        const auto buffer = static_cast<char*>(std::malloc(size + 1));
        if (!buffer)
        {
            return nullptr;
        }

        std::memcpy(buffer, csv.data(), size);
        buffer[size] = '\0';

        return buffer;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << std::endl;
        return nullptr;
    }
}

void show_help() noexcept
{
    std::cout << maze_apply_wrapper("--help") << "\n";
}

void show_version() noexcept
{
    std::cout << maze_apply_wrapper("--version") << "\n";
}

void show_active_maze() noexcept
{
    std::ranges::for_each(active_maze, [](const auto& c)
    {
        std::visit([](const auto& value)
        {
            std::cout << value << " ";
        }, c);
    });
}
