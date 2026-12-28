#include <MazeBuilder/state_utils.h>

#include <MazeBuilder/algos.h>
#include <MazeBuilder/args.h>
#include <MazeBuilder/async_logger.h>
#include <MazeBuilder/configurator.h>
#include <MazeBuilder/grid_interface.h>
#include <MazeBuilder/grid_operations.h>
#include <MazeBuilder/mask.h>
#include <MazeBuilder/output_formats.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/runtime_app.h>
#include <MazeBuilder/state.h>

#include <fmt/format.h>

#include <algorithm>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace mazes
{
    namespace
    {
        void log_ignored(const std::string_view what, const std::string_view value, const std::exception& e) noexcept
        {
            try
            {
                async_logger::instance()->log(fmt::format("Ignoring invalid {} '{}': {}\n", what, value, e.what()));
            }
            catch (...)
            {
                // Logging must never terminate the application.
            }
        }

        state::ID to_state_from_output_format(output_format of) noexcept
        {
            switch (of)
            {
            case output_format::JPG:
            case output_format::JPEG:
            case output_format::BMP:
            case output_format::PNG:
                return state::ID::WRITE_TO_IMAGE;
            case output_format::PLAIN_TEXT:
            case output_format::PLAIN_TEXT_ALT:
            case output_format::JSON:
            case output_format::STDOUT:
                return state::ID::WRITE_TO_STRING;
            case output_format::OBJ:
                return state::ID::WRITE_TO_WF_OBJ;
            default:
                return state::ID::EMPTY;
            }
        }

        /// @brief Struct to hold distance settings parsed from arguments
        struct distance_settings final
        {
            bool enabled{false};
            int start{configurator::DEFAULT_DISTANCES_START};
            int end{configurator::DEFAULT_DISTANCES_END};
        };

        distance_settings parse_distance_settings(const std::unordered_map<std::string, std::string>& args) noexcept
        {
            distance_settings settings{};

            settings.enabled = args.contains(args::DISTANCES_WORD_STR);

            if (settings.enabled)
            {
                if (const auto it = args.find(args::DISTANCES_WORD_STR); it != args.cend())
                {
                    std::string range = it->second;
                    if (range.starts_with('='))
                    {
                        range.erase(range.begin());
                    }
                    if (range.size() >= 3 && range.front() == '[' && range.back() == ']')
                    {
                        range = range.substr(1, range.size() - 2);
                        if (const auto colon = range.find(':'); colon != std::string::npos)
                        {
                            const auto start_text = range.substr(0, colon);
                            const auto end_text = range.substr(colon + 1);
                            try
                            {
                                if (!start_text.empty())
                                {
                                    settings.start = std::stoi(start_text);
                                }
                                if (!end_text.empty())
                                {
                                    settings.end = std::stoi(end_text);
                                }
                            }
                            catch (const std::exception& e)
                            {
                                log_ignored("distances range", it->second, e);
                            }
                        }
                    }
                }
            }

            if (const auto it = args.find(args::DISTANCES_START_VAL_STR); it != args.cend())
            {
                try
                {
                    settings.start = std::stoi(it->second);
                }
                catch (const std::exception& e)
                {
                    log_ignored("distances start", it->second, e);
                }
            }
            if (const auto it = args.find(args::DISTANCES_END_VAL_STR); it != args.cend())
            {
                try
                {
                    settings.end = std::stoi(it->second);
                }
                catch (const std::exception& e)
                {
                    log_ignored("distances end", it->second, e);
                }
            }

            return settings;
        }
    }

    /// @brief Parses the maze dimensions from the given arguments.
    /// @param args The arguments containing the dimension information.
    /// @param rows Reference to store the number of rows.
    /// @param cols Reference to store the number of columns.
    /// @param levels Reference to store the number of levels.
    void state_utils::parse_dimensions(const std::unordered_map<std::string, std::string>& args, unsigned int& rows,
                                       unsigned int& cols,
                                       unsigned int& levels) noexcept
    {
        if (const auto it = args.find(args::ROW_WORD_STR); it != args.cend())
        {
            try
            {
                rows = static_cast<unsigned int>(std::stoul(it->second));
            }
            catch (const std::exception& e)
            {
                log_ignored("rows", it->second, e);
            }
        }
        if (const auto it = args.find(args::COLUMN_WORD_STR); it != args.cend())
        {
            try
            {
                cols = static_cast<unsigned int>(std::stoul(it->second));
            }
            catch (const std::exception& e)
            {
                log_ignored("columns", it->second, e);
            }
        }
        if (const auto it = args.find(args::LEVEL_WORD_STR); it != args.cend())
        {
            try
            {
                levels = static_cast<unsigned int>(std::stoul(it->second));
            }
            catch (const std::exception& e)
            {
                log_ignored("levels", it->second, e);
            }
        }

        rows = std::clamp(rows, 1u, configurator::MAX_ROWS);
        cols = std::clamp(cols, 1u, configurator::MAX_COLUMNS);
        // 2D output tiles levels as mazes `cols` per row for at most `rows` rows.
        const auto max_levels = output_state_for(args) == state::ID::WRITE_TO_WF_OBJ
                                    ? configurator::MAX_LEVELS
                                    : std::min(configurator::MAX_LEVELS, rows * cols);
        levels = std::clamp(levels, 1u, max_levels);
    }

    /// @brief Checks if the "distances" argument is present in the given arguments.
    /// @details This function checks if the "distances" argument is present in the provided
    /// @param args
    /// @return
    bool state_utils::has_distances(const std::unordered_map<std::string, std::string>& args) noexcept
    {
        return parse_distance_settings(args).enabled;
    }

    // default_algo = DFS
    [[nodiscard]] configurator state_utils::build_configurator(const args& a, const algo default_algo) noexcept
    {
        std::unordered_map<std::string, std::string> front;
        try
        {
            front = a.front();
        }
        catch (const std::exception& e)
        {
            log_ignored("arguments", "", e);
        }

        unsigned int rows = configurator::MAX_ROWS;
        unsigned int cols = configurator::MAX_COLUMNS;
        unsigned int levels = 1u;

        std::string mask_source;
        if (const auto it = front.find(args::MASK_WORD_STR); it != front.cend() && !it->second.empty())
        {
            mask_source = it->second;
            try
            {
                const auto temp_mask = mask::from_source(mask_source);
                rows = temp_mask.rows();
                cols = temp_mask.columns();
            }
            catch (const std::exception& e)
            {
                log_ignored("mask", "", e);
            }
        }
        else
        {
            parse_dimensions(front, rows, cols, levels);
        }

        const auto distances = parse_distance_settings(front);

        auto selected_algo = default_algo;
        if (const auto it = front.find(args::ALGO_ID_WORD_STR); it != front.cend())
        {
            try
            {
                selected_algo = to_algo_from_sv(it->second);
            }
            catch (const std::exception& e)
            {
                log_ignored("algorithm", it->second, e);
            }
        }

        return configurator{}
               .ensure_rows(rows)
               .ensure_columns(cols)
               .ensure_levels(levels)
               .ensure_distances(distances.enabled)
               .ensure_distances_start(distances.start)
               .ensure_distances_end(distances.end)
               .ensure_algo_id(selected_algo)
               .ensure_mask_source(mask_source);
    }

    /// @brief Determines the output state based on the given arguments.
    /// @param args The arguments containing the output information.
    /// @return The corresponding state::ID for the output.
    state::ID state_utils::output_state_for(const std::unordered_map<std::string, std::string>& args) noexcept
    {
        auto output_state = state::ID::WRITE_TO_STRING;
        if (const auto it = args.find(args::OUTPUT_ID_WORD_STR); it != args.cend() && !it->second.empty())
        {
            std::string e;
            if (const auto ext{std::filesystem::path(it->second).extension().string()}; !ext.empty())
            {
                e = ext.substr(1);
            }
            const auto bare_format = stdout_format_from_sv(it->second);
            if (args.contains(args::BASE64_WORD_STR) &&
                base64_stdout_image_format(it->second) != output_format::TOTAL)
            {
                return state::ID::WRITE_TO_IMAGE;
            }
            const auto output = bare_format != output_format::TOTAL ? bare_format : output_format_or_default(e);
            output_state = to_state_from_output_format(output);
            if (output_state == state::ID::EMPTY)
            {
                output_state = state::ID::WRITE_TO_STRING;
            }
        }

        return output_state;
    }

    bool state_utils::advance_args(const runtime_app::context& ctx) noexcept
    {
        if (auto* args_mapper = ctx.get_args_manager())
        {
            try
            {
                const auto& parsed_args = args_mapper->get(args_identifier::PARSED);
                return parsed_args.pop_front() && parsed_args.count() > 0;
            }
            catch (const std::exception& e)
            {
                log_ignored("parsed arguments", "", e);
            }
        }
        return false;
    }

    // Reseeds rng from the parsed "seed" arg so repeated apply() calls with the same
    // seed reproduce identical topology; the rng is otherwise shared and keeps advancing.
    void state_utils::reseed_from_args(const std::unordered_map<std::string, std::string>& args,
                                       const randomizer& rng) noexcept
    {
        if (const auto it = args.find(args::SEED_WORD_STR); it != args.cend())
        {
            try
            {
                rng.seed(std::stoull(it->second));
            }
            catch (const std::exception& e)
            {
                log_ignored(args::SEED_WORD_STR, it->second, e);
            }
        }
    }

    /// @brief Resets the grid's topology (links) before each generation.
    /// @details resize() always clears cell links even when dimensions are unchanged;
    /// without this, repeated maze generation at the same size (e.g. rebuilding on
    /// keypress) would keep linking new random walls on top of the previous maze's
    /// links, so the maze gradually loses walls / becomes fully open over time.
    /// @param ops Pointer to the grid operations.
    /// @param rows Desired number of rows.
    /// @param cols Desired number of columns.
    /// @param levels Desired number of levels.
    void state_utils::check_before_resize(grid_operations* ops, const unsigned int rows, const unsigned int cols,
                                          const unsigned int levels) noexcept
    {
        if (ops == nullptr)
        {
            async_logger::instance()->log("grid_operations pointer is null");
            return;
        }

        ops->resize({
            static_cast<std::uint8_t>(rows), static_cast<std::uint8_t>(cols), static_cast<std::uint8_t>(levels)
        });
    }
} // namespace mazes
