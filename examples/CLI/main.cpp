/// @file main.cpp
/// @brief Main entry point for the maze builder CLI application
/// @details This application generates mazes based on command line arguments
/// @details It supports various algorithms and output formats
/// @details The application can also be compiled to WebAssembly for use in web applications
/// @author zmertens

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <unordered_map>
#include <vector>

#include <MazeBuilder/async_logger.h>
#include <MazeBuilder/buildinfo.h>
#include <MazeBuilder/configurator.h>
#include <MazeBuilder/runtime_app.h>
#include <MazeBuilder/singleton_base.h>

namespace
{
    class command_line_parser : public mazes::singleton_base<command_line_parser>
    {
        enum class HelpPartsIndex : unsigned int
        {
            ALGOS = 0,
            OUTPUT_FORMATS = 1,
            TOTAL = 2
        };

        std::unordered_map<HelpPartsIndex, std::string> help_parts;

    public:
        command_line_parser() noexcept
        {
            append_algos_and_set();
            append_outputs_and_set();
        }

        [[nodiscard]] std::string version() const noexcept
        {
            return "v" + std::string{mazes::buildinfo::VERSION} + " - " + std::string{mazes::buildinfo::COMMIT_SHA};
        }

        void append_algos_and_set() noexcept
        {
            std::string result;
            for (auto algo = 0; algo < static_cast<unsigned int>(mazes::algo::TOTAL); ++algo)
            {
                if (!result.empty())
                {
                    result += ", ";
                }
                result += std::string{mazes::to_sv_from_algo(static_cast<mazes::algo>(algo))};
            }
            help_parts.insert_or_assign(HelpPartsIndex::ALGOS, result);
        }

        void append_outputs_and_set() noexcept
        {
            std::string result;
            for (auto output = 0; output < static_cast<unsigned int>(mazes::output_format::TOTAL); ++output)
            {
                if (!result.empty())
                {
                    result += ", ";
                }
                result += std::string{mazes::to_sv_from_output_format(static_cast<mazes::output_format>(output))};
            }
            help_parts.insert_or_assign(HelpPartsIndex::OUTPUT_FORMATS, result);
        }

        [[nodiscard]] std::string help() const noexcept
        {
            static std::string MAZE_BUILDER_CLI_NAME{"mazebuildercli"};
            return MAZE_BUILDER_CLI_NAME + " " + version() + "\n\n" +
                "Converts mazes to terminal output and into simple data formats\n\n"
                "Example: " + MAZE_BUILDER_CLI_NAME + " -r 14 -c 10 -a binary_tree\n\n"
                "Example: " + MAZE_BUILDER_CLI_NAME + " --rows=5 --columns=6 --algo=dfs --output=obj --base64\n\n"
                "Example: " + MAZE_BUILDER_CLI_NAME + " -r 20 -c 15 -s 1 -o OBJ -a prims\n\n"
                "Example: " + MAZE_BUILDER_CLI_NAME + " --mask=\"X....\\n.XXX.\\n....X\" --output=stdout\n\n"
                "** Commands are case-sensitive! **\n\n"
                "\t-a, --algo         algorithm to apply to maze links\n"
                "\t                     [" +
                help_parts.at(HelpPartsIndex::ALGOS) + "]\n"
                "\t-b, --base64       encode output as base64 (files use the .base64 extension)\n"
                "\t                     bare png, jpg, jpeg, or bmp selects Base64 image on stdout\n"
                "\t-c, --columns      columns [max: " +
                std::to_string(mazes::configurator::MAX_COLUMNS) + "]\n"
                "\t-d, --distances    count cells with optional [start, end] inclusive\n"
                "\t                     example: '-d [0:10]' or '-d[1:]'\n"
                "\t-h, --help         display this help message\n"
                "\t-j, --json         run with arguments in JSON format\n"
                "\t-l, --levels       levels [max: " +
                std::to_string(mazes::configurator::MAX_LEVELS) + "]\n"
                "\t-m, --mask         load mask from text file or inline string\n"
                "\t-s, --seed         seed for the number generator\n"
                "\t-r, --rows         rows [max: " +
                std::to_string(mazes::configurator::MAX_ROWS) + "]\n"
                "\t-o, --output       output format [" +
                help_parts.at(HelpPartsIndex::OUTPUT_FORMATS) + "]\n"
                "\t-v, --version      display program version\n";
        }

        [[nodiscard]] std::string run(const std::string& arguments) const noexcept
        {
            if (const auto maze = mazes::runtime_app::instance())
            {
                return std::string{maze->apply(arguments)};
            }
            return {};
        }
    }; // class
}

static auto parser = std::make_shared<command_line_parser>();

#if defined(__EMSCRIPTEN__)

#include <emscripten/bind.h>

std::shared_ptr<command_line_parser> get()
{
    return parser;
}

EMSCRIPTEN_BINDINGS (cli_module)
{
    emscripten::function("get", &get);
    emscripten::class_<command_line_parser>("cli")
        .smart_ptr<std::shared_ptr<command_line_parser>>("shared_ptr<command_line_parser>")
        .function("help", &command_line_parser::help)
        .function("version", &command_line_parser::version)
        .function("run", &command_line_parser::run);

    emscripten::register_vector<std::string>("StringVector");
}

#endif // EMSCRIPTEN_BINDINGS

int main(const int argc, char* argv[])
{
#if defined(__EMSCRIPTEN__)

    return EXIT_SUCCESS;
#endif

    // Return true on first match, false otherwise
    auto check_for_matches = [](const std::vector<std::string>& vec, const auto&... args) -> bool
    {
        return ((std::find(vec.cbegin(), vec.cend(), args) != vec.cend()) || ...);
    };

    auto&& maze = mazes::runtime_app::instance();

    auto&& logger = mazes::async_logger::instance();
    std::mutex mtx;
    std::vector<std::string> logs;
    logs.reserve(100);
    logger->set_sink([&logs, &mtx](auto msg)
    {
        std::lock_guard lock(mtx);
        logs.emplace_back(msg);
    });

    // Copy command arguments and skip the program name
    const std::vector<std::string> args_vec{argv + 1, argv + argc};

    static constexpr auto HELP_FLAG{"-h"};
    static constexpr auto HELP_OPTION{"--help"};
    static constexpr auto VERSION_FLAG{"-v"};
    static constexpr auto VERSION_OPTION{"--version"};

    std::string output;
    if (args_vec.empty() || check_for_matches(std::cref(args_vec), HELP_FLAG, HELP_OPTION))
    {
        output = parser->help();
    }
    else if (check_for_matches(std::cref(args_vec), VERSION_FLAG, VERSION_OPTION))
    {
        output = parser->version();
    }
    else
    {
        std::string concatenated_args{};
        std::ranges::for_each(args_vec, [&concatenated_args](const auto& arg)
        {
            concatenated_args += arg + " ";
        });

        output = maze->apply(concatenated_args);
    }

#if defined(MAZE_DEBUG)
    maze->dump_logs();
#endif

    logger->flush();

    std::ranges::for_each(std::as_const(logs), [](const auto& msg)
    {
        std::cerr << msg << "\n";
    });
    if (!output.empty())
    {
        std::cout << output << "\n";
    }

    return EXIT_SUCCESS;
} // main
