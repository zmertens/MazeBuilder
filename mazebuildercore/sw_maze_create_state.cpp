#include <MazeBuilder/sw_maze_create_state.h>

#include <MazeBuilder/lab.h>

#include <string>

namespace mazes
{
    sw_maze_create_state::sw_maze_create_state(const runtime_app::context& ctx, runtime_stack* rs)
        : link_maze_and_create_state(ctx, rs)
    {
    }

    algo sw_maze_create_state::get_algo_id() const noexcept
    {
        return algo::SIDEWINDER;
    }

    std::any sw_maze_create_state::create([[maybe_unused]] const args& a, randomizer& rng) noexcept
    {
        return run_link_algorithm([&rng](const grid_operations& ops)
        {
            return lab::sidewinder(ops, rng);
        });
    }
} // namespace mazes
