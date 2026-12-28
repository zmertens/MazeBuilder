#include <MazeBuilder/masked_grid.h>

#include <MazeBuilder/cell.h>
#include <MazeBuilder/grid.h>
#include <MazeBuilder/mask.h>

namespace mazes
{
    masked_grid::masked_grid(
        std::uint8_t width,
        std::uint8_t length,
        std::uint8_t height) : grid(width, length, height), m_mask(width, length)
    {
    }

    masked_grid::masked_grid(mask m)
        : grid(static_cast<std::uint8_t>(m.rows()), static_cast<std::uint8_t>(m.columns())),
          m_mask(std::move(m))
    {
    }

    std::shared_ptr<cell> masked_grid::search(const int index) const noexcept
    {
        const auto [rows, columns, levels] = get_dimensions();
        const int col = index % static_cast<int>(columns);

        if (const int row = index / static_cast<int>(columns) % static_cast<int>(rows); !m_mask(
            static_cast<unsigned int>(row), static_cast<unsigned int>(col)))
        {
            return nullptr;
        }

        return grid::search(index);
    }

    std::size_t masked_grid::num_cells() const noexcept
    {
        return m_mask.count();
    }

    const mask& masked_grid::get_mask() const noexcept
    {
        return m_mask;
    }

    std::shared_ptr<cell> masked_grid::random_cell(randomizer& rng) const noexcept
    {
        const auto [row, col] = m_mask.random_location(rng);
        const auto [rows, columns, levels] = get_dimensions();
        const int index = static_cast<int>(row * columns + col);
        return grid::search(index);
    }
} // namespace mazes
