// Bridges the MazeBuilder runtime into the maze state tree C API (see maze_builder_wrapper.h)

#include "maze_builder_wrapper.h"

#include <MazeBuilder/bytes.h>
#include <MazeBuilder/runtime_app.h>

#include <cctype>
#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace
{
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
                token[1] == '6' && token[2] == '4')
            {
                return true;
            }
        }
        return false;
    }

    std::string_view apply_args(const char* args)
    {
        const auto app = mazes::runtime_app::instance();
        return app ? app->apply(args) : std::string_view{};
    }
} // namespace

int mb_tree_put_maze(mb_state_tree* tree, const char* args, const double epoch, const size_t* action_ids,
                     const size_t action_count, mb_state_view* out) noexcept
{
    if (!tree || !args)
    {
        return -1;
    }

    try
    {
        const std::string output{apply_args(args)};
        std::string trimmed{output};
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back())))
        {
            trimmed.pop_back();
        }
        if (trimmed.empty())
        {
            return -1;
        }

        // Encode the raw text (including trailing newline) to match what --base64 produces
        const auto already_encoded = requests_base64_output(args) && mb_state_is_base64(trimmed.c_str());
        const auto b64 = already_encoded ? trimmed : mazes::bytes::encode(output);
        const auto result = mb_tree_put(tree, b64.c_str(), epoch, action_ids, action_count);
        if (result >= 0 && out)
        {
            mb_tree_get(tree, b64.c_str(), epoch, out);
        }
        return result;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << std::endl;
    }
    return -1;
}
