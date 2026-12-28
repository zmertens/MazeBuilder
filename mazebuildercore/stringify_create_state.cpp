#include <MazeBuilder/stringify_create_state.h>
#include <MazeBuilder/async_logger.h>
#include <MazeBuilder/configurator.h>
#include <MazeBuilder/grid_interface.h>
#include <MazeBuilder/io_utils.h>
#include <MazeBuilder/resource_identifiers.h>
#include <MazeBuilder/runtime_stack.h>
#include <MazeBuilder/string_utils.h>

#include <fmt/format.h>

#include <exception>
#include <string>

namespace mazes
{
    stringify_create_state::stringify_create_state(const runtime_app::context& ctx, runtime_stack* rs)
        : write_to_output_state(ctx, rs)
    {
    }

    bool stringify_create_state::write_output(const std::string& output_target,
                                              const std::string& output_content) noexcept
    {
        return io_utils::write_file(output_target, output_content);
    }

    std::any stringify_create_state::create(const args& a, [[maybe_unused]] randomizer& rng) noexcept
    {
        const auto config = make_config(a);

        const auto grid_id = config.distances() ? grid_identifier::DISTANCE : grid_identifier::BASIC;
        try
        {
            m_output = string_utils::stringify_grid(grid_mapper->get(grid_id));
            return m_output;
        }
        catch (const std::exception& e)
        {
            async_logger::instance()->log(fmt::format("Stringify failed: {}\n", e.what()));
            return {};
        }
    }
} // namespace mazes
