#include <MazeBuilder/distance_grid.h>

#include <MazeBuilder/bytes.h>
#include <MazeBuilder/cell.h>
#include <MazeBuilder/distances.h>
#include <MazeBuilder/grid.h>
#include <MazeBuilder/grid_operations.h>
#include <MazeBuilder/mask.h>

#include <algorithm>
#include <deque>
#include <limits>
#include <stdexcept>
#include <span>
#include <vector>

namespace mazes
{
    /// @brief Constructs a distance_grid object with specified dimensions and initializes the distance calculations.
    /// @param width 1
    /// @param length 1
    /// @param levels 1
    distance_grid::distance_grid(const unsigned int width, const unsigned int length, const unsigned int levels)
        : m_grid{
            std::make_unique<grid>(static_cast<std::uint8_t>(width), static_cast<std::uint8_t>(length),
                                   static_cast<std::uint8_t>(levels))
        }
    {
    }

    std::string distance_grid::contents_of(std::shared_ptr<cell> const& c) const noexcept
    {
        if (m_distances && c)
        {
            // Check if the cell exists in our distance map
            if (m_distances->contains(m_grid->operations().index_of(c)))
            {
                if (const auto d = m_distances->operator[](m_grid->operations().index_of(c)); d >= 0)
                {
                    return bytes::to_base36_str(d);
                }
            }
        }

        // Fall back to default representation if no distance info available
        return m_grid->contents_of(c);
    }

    std::uint32_t distance_grid::background_color_for(std::shared_ptr<cell> const& c) const noexcept
    {
        return m_grid->background_color_for(cref(c));
    }

    /// @brief Calculates distances from the same cell position in each maze level.
    /// @param start_index Index of the start cell; its position within the level is reused.
    /// @param end_index The difference from start_index caps the distance in each level; -1 is unlimited.
    void distance_grid::calculate_distances(const int start_index, const int end_index) noexcept
    {
        calculate_distances(start_index, end_index, {});
    }

    void distance_grid::calculate_distances(const int start_index, const int end_index,
                                            const std::string_view mask_source) noexcept
    {
        try
        {
            const auto& grid_ops = m_grid->operations();

            int resolved_start = start_index;
            int resolved_end = end_index;
            int mask_distance = -1;
            if (!mask_source.empty())
            {
                const auto mask = mask::from_source(mask_source);
                if (end_index != -1)
                {
                    mask_distance = end_index - start_index;
                }
                int ordinal = 0;
                resolved_start = -1;
                resolved_end = -1;
                for (unsigned int row = 0; row < mask.rows() && resolved_start < 0; ++row)
                {
                    for (unsigned int col = 0; col < mask.columns(); ++col)
                    {
                        if (!mask(row, col))
                        {
                            continue;
                        }
                        if (ordinal == start_index)
                        {
                            resolved_start = static_cast<int>(row * mask.columns() + col);
                        }
                        ++ordinal;
                    }
                }
                if (end_index != -1)
                {
                    ordinal = 0;
                    for (unsigned int row = 0; row < mask.rows(); ++row)
                    {
                        for (unsigned int col = 0; col < mask.columns(); ++col)
                        {
                            if (!mask(row, col))
                            {
                                continue;
                            }
                            if (ordinal == end_index)
                            {
                                resolved_end = static_cast<int>(row * mask.columns() + col);
                                break;
                            }
                            ++ordinal;
                        }
                        if (resolved_end >= 0)
                        {
                            break;
                        }
                    }
                }
            }

            const auto start_cell = grid_ops.search(resolved_start);
            if (!start_cell)
            {
                throw std::runtime_error("Invalid start cell index.");
            }

            const auto [rows, cols, levels] = grid_ops.get_dimensions();
            const int cells_per_level = rows * cols;
            const int num_cells = static_cast<int>(grid_ops.num_cells());
            if (cells_per_level <= 0 || num_cells <= 0)
            {
                return;
            }

            m_distances = std::make_shared<distances>(grid_ops.index_of(start_cell));
            std::vector<std::uint8_t> visited(static_cast<std::size_t>(num_cells), 0u);
            std::deque<std::int32_t> queue;

            const auto max_distance = (mask_distance != -1)
                                          ? static_cast<std::int64_t>(mask_distance)
                                          : (resolved_end != -1)
                                          ? (static_cast<std::int64_t>(resolved_end) - resolved_start)
                                          : std::numeric_limits<int>::max();

            // The levels are disconnected, so each needs its own BFS root.
            const int start_offset = resolved_start % cells_per_level;
            for (int level = 0; level < levels; ++level)
            {
                const int root = level * cells_per_level + start_offset;
                queue.push_back(root);
                visited[static_cast<std::size_t>(root)] = 1u;
                m_distances->set(root, 0);
            }

            grid_operations::neighbor_buffer neighbor_buf;
            while (!queue.empty())
            {
                const std::int32_t current_index = queue.front();
                queue.pop_front();

                const auto current_cell = grid_ops.search(current_index);
                if (!current_cell)
                {
                    continue;
                }

                const int current_distance = (*m_distances)[current_index];

                // If end_index is specified (not -1) and we've reached it, stop processing
                if (current_distance >= max_distance)
                {
                    continue;
                }

                // Get all neighbors
                const auto neighbor_count = grid_ops.collect_neighbors(current_cell, neighbor_buf);
                for (const auto& neighbor : std::span(neighbor_buf).first(neighbor_count))
                {
                    if (!neighbor)
                    {
                        continue;
                    }

                    const std::int32_t neighbor_index = grid_ops.index_of(neighbor);

                    // Skip if already visited
                    if (neighbor_index < 0 || neighbor_index >= num_cells)
                    {
                        continue;
                    }

                    if (visited[static_cast<std::size_t>(neighbor_index)] != 0u)
                    {
                        continue;
                    }

                    // Only follow passages that exist (cells that are linked)
                    if (!current_cell->is_linked(neighbor))
                    {
                        continue;
                    }

                    const int next_distance = current_distance + 1;

                    // If end_index is specified, don't exceed the distance range
                    if (next_distance > max_distance)
                    {
                        continue;
                    }

                    // Mark as visited and set distance
                    visited[static_cast<std::size_t>(neighbor_index)] = 1u;
                    m_distances->set(neighbor_index, next_distance);
                    queue.push_back(neighbor_index);
                }
            }
        }
        catch (const std::exception&)
        {
        }
    }

    std::shared_ptr<distances> distance_grid::get_distances() const noexcept
    {
        return this->m_distances;
    }

    // Delegate to embedded grid
    grid_operations& distance_grid::operations() noexcept
    {
        return m_grid->operations();
    }

    const grid_operations& distance_grid::operations() const noexcept
    {
        return m_grid->operations();
    }
} // namespace mazes
