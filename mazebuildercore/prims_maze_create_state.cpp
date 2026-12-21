#include <MazeBuilder/prims_maze_create_state.h>

#include <MazeBuilder/lab.h>

#include <string>

namespace mazes
{
    prims_maze_create_state::prims_maze_create_state(const runtime_app::context& ctx, runtime_stack* rs)
        : link_maze_and_create_state(ctx, rs)
    {
    }

    algo prims_maze_create_state::get_algo_id() const noexcept
    {
        return algo::PRIMS;
    }

    std::any prims_maze_create_state::create([[maybe_unused]] const args& a, randomizer& rng) noexcept
    {
        return run_link_algorithm([&rng](const grid_operations& ops)
        {
            return lab::prims(ops, rng);
        });
    }
} // namespace mazes
