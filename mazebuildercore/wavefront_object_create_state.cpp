#include <MazeBuilder/wavefront_object_create_state.h>
#include <MazeBuilder/async_logger.h>
#include <MazeBuilder/buildinfo.h>
#include <MazeBuilder/configurator.h>
#include <MazeBuilder/grid_interface.h>
#include <MazeBuilder/grid_operations.h>
#include <MazeBuilder/io_utils.h>
#include <MazeBuilder/output_formats.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/runtime_stack.h>

#include <fmt/format.h>

#include <array>
#include <exception>
#include <sstream>
#include <vector>

namespace mazes
{
    wavefront_object_create_state::wavefront_object_create_state(const runtime_app::context& ctx, runtime_stack* rs)
        : write_to_output_state(ctx, rs)
    {
    }

    bool wavefront_object_create_state::write_output(const std::string& output_target,
                                                     const std::string& output_content) noexcept
    {
        // STDOUT is valid, so to_sv_from_output_format cannot throw
        if (output_target.empty()
            // cppcheck-suppress throwInNoexceptFunction
            || output_target == to_sv_from_output_format(output_format::STDOUT))
        {
            return true;
        }
        return io_utils::write_file(output_target, output_content);
    }

    std::any wavefront_object_create_state::create(const args& a, randomizer& rng) noexcept
    {
        const auto config = make_config(a);

        try
        {
            auto& grid_ref = grid_mapper->get(current_grid_id);
            auto& grid_ops = grid_ref.operations();

            constexpr float WALL_HEIGHT = 1.0f;
            float wall_thickness = rng.get_float(0.05f, 0.1f);

            std::vector<std::array<float, 3>> vertices;
            std::vector<std::array<unsigned int, 4>> faces;

            auto append_box = [&](float x0, float y0, float z0, float x1, float y1, float z1)
            {
                // OBJ indices are 1-based, not 0-based.
                const auto base = static_cast<unsigned int>(vertices.size()) + 1u;

                vertices.push_back({x0, y0, z0});
                vertices.push_back({x1, y0, z0});
                vertices.push_back({x1, y1, z0});
                vertices.push_back({x0, y1, z0});
                vertices.push_back({x0, y0, z1});
                vertices.push_back({x1, y0, z1});
                vertices.push_back({x1, y1, z1});
                vertices.push_back({x0, y1, z1});

                faces.push_back({base + 4u, base + 5u, base + 6u, base + 7u});
                faces.push_back({base + 1u, base + 0u, base + 3u, base + 2u});
                faces.push_back({base + 3u, base + 7u, base + 6u, base + 2u});
                faces.push_back({base + 0u, base + 1u, base + 5u, base + 4u});
                faces.push_back({base + 1u, base + 2u, base + 6u, base + 5u});
                faces.push_back({base + 0u, base + 4u, base + 7u, base + 3u});
            };

            auto append_horizontal_wall = [&](float x0, float z, float x1, float y_base)
            {
                append_box(x0, y_base, z - wall_thickness * 0.5f,
                           x1, y_base + WALL_HEIGHT, z + wall_thickness * 0.5f);
            };

            auto append_vertical_wall = [&](float x, float z0, float z1, float y_base)
            {
                append_box(x - wall_thickness * 0.5f, y_base, z0,
                           x + wall_thickness * 0.5f, y_base + WALL_HEIGHT, z1);
            };

            for (unsigned int lv = 0; lv < config.levels(); ++lv)
            {
                const float y_base = static_cast<float>(lv) * WALL_HEIGHT;

                for (unsigned int row = 0; row < config.rows(); ++row)
                {
                    for (unsigned int col = 0; col < config.columns(); ++col)
                    {
                        const auto index = static_cast<int>(lv * config.rows() * config.columns() + row * config.
                            columns() +
                            col);
                        const auto current = grid_ops.search(index);
                        if (!current)
                        {
                            continue;
                        }

                        const auto x0 = static_cast<float>(col);
                        const auto x1 = static_cast<float>(col + 1u);
                        const auto z0 = static_cast<float>(row);
                        const auto z1 = static_cast<float>(row + 1u);

                        const auto north = grid_ops.get_north(current);
                        const auto south = grid_ops.get_south(current);
                        const auto east = grid_ops.get_east(current);
                        const auto west = grid_ops.get_west(current);

                        if (row == 0u && !(north && current->is_linked(north)))
                        {
                            append_horizontal_wall(x0, z0, x1, y_base);
                        }
                        if (col == 0u && !(west && current->is_linked(west)))
                        {
                            append_vertical_wall(x0, z0, z1, y_base);
                        }
                        if (!(east && current->is_linked(east)))
                        {
                            append_vertical_wall(x1, z0, z1, y_base);
                        }
                        if (!(south && current->is_linked(south)))
                        {
                            append_horizontal_wall(x0, z1, x1, y_base);
                        }
                    }
                }
            }

            if (vertices.empty() || faces.empty())
            {
                return {};
            }

            std::ostringstream result;
            result << fmt::format("# Maze Builder v{} ({})\n", buildinfo::VERSION, buildinfo::COMMIT_SHA);
            result << "# rows=" << config.rows() << " columns=" << config.columns() << " levels=" << config.levels() <<
                "\n\n";

            for (const auto& vertex : vertices)
            {
                result << "v " << vertex[0] << ' ' << vertex[1] << ' ' << vertex[2] << "\n";
            }

            result << "\n";
            for (const auto& face : faces)
            {
                result << "f " << face[0] << ' ' << face[1] << ' ' << face[2] << ' ' << face[3] << "\n";
            }

            m_output = result.str();
            return m_output;
        }
        catch (const std::exception& e)
        {
            async_logger::instance()->log(fmt::format("Wavefront generation failed: {}\n", e.what()));
            return {};
        }
    }
} // namespace mazes
