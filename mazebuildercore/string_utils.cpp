#include <MazeBuilder/string_utils.h>

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string_view>
#include <unordered_set>
#include <filesystem>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <vector>

#include <fmt/format.h>

#include <MazeBuilder/barriers.h>
#include <MazeBuilder/grid_interface.h>
#include <MazeBuilder/grid_operations.h>
#include <MazeBuilder/randomizer.h>

namespace mazes
{
    std::string string_utils::concat(const std::string& a, const std::string& b) noexcept
    {
        return fmt::format("{}{}", a, b);
    }

    std::string string_utils::ensure_mask_source(
        const std::string_view pattern, const unsigned int repetitions, const bool ensure_border)
    {
        if (pattern.empty() || repetitions == 0)
        {
            throw std::invalid_argument("Mask pattern and repetition count must be nonempty and positive");
        }

        std::vector<std::string> rows;
        strsplit(pattern, rows, '\n');
        for (auto& row : rows)
        {
            if (row.ends_with('\r'))
            {
                row.pop_back();
            }
            if (row.empty() || row.size() != rows.front().size())
            {
                throw std::invalid_argument("Mask pattern must have nonempty rows of equal width");
            }
        }

        std::string result;
        const auto limit = result.max_size();
        const std::size_t border_size = ensure_border ? 2u : 0u;
        if (rows.front().size() > (limit - border_size - 1) / repetitions ||
            rows.size() > (limit - border_size) / repetitions)
        {
            throw std::length_error("Replicated mask dimensions are too large");
        }
        const auto width = rows.front().size() * repetitions;
        const auto height = rows.size() * repetitions;
        if (height + border_size > limit / (width + border_size + 1))
        {
            throw std::length_error("Replicated mask string is too large");
        }
        result.reserve((height + border_size) * (width + border_size + 1) - 1);
        if (ensure_border)
        {
            const std::string border(width + 2, 'X');
            result += border;
        }
        for (unsigned int vertical = 0; vertical < repetitions; ++vertical)
        {
            for (const auto& row : rows)
            {
                if (!result.empty())
                {
                    result += '\n';
                }
                if (ensure_border) result += 'X';
                for (unsigned int horizontal = 0; horizontal < repetitions; ++horizontal)
                {
                    result += row;
                }
                if (ensure_border) result += 'X';
            }
        }
        if (ensure_border)
        {
            result += '\n';
            result.append(width + 2, 'X');
        }
        return result;
    }

    std::string string_utils::stringify_grid(const grid_interface& grid)
    {
        const auto& ops = grid.operations();
        const auto [rows, cols, levels] = ops.get_dimensions();

        // Keep cells compact unless labels need more room.
        std::size_t cell_width = 3u;
        for (const auto& c : ops.cells())
        {
            if (c)
            {
                cell_width = std::max(cell_width, grid.contents_of(c).length());
            }
        }

        constexpr char H_WALL = static_cast<char>(Barrier::HORIZONTAL);
        constexpr char V_WALL = static_cast<char>(Barrier::VERTICAL);
        constexpr char CORNER = static_cast<char>(Barrier::CORNER);
        constexpr char BLOCKED = static_cast<char>(Barrier::BLOCKED);

        const std::string horizontal_wall(cell_width, H_WALL);
        const std::string horizontal_gap(cell_width, ' ');

        auto render_level = [&](const int level)
        {
            const int base = level * rows * cols;
            std::vector<std::string> lines;
            lines.reserve(rows * 2u + 1u);

            std::string border(1, CORNER);
            for (int col = 0; col < cols; ++col)
            {
                border += horizontal_wall;
                border += CORNER;
            }
            lines.push_back(std::move(border));

            for (int row = 0; row < rows; ++row)
            {
                std::string top(1, V_WALL);
                std::string bottom(1, CORNER);
                for (int col = 0; col < cols; ++col)
                {
                    const auto c = ops.search(base + row * cols + col);
                    const auto east = c ? ops.get_east(c) : nullptr;
                    const auto south = c ? ops.get_south(c) : nullptr;

                    const auto content = c ? grid.contents_of(c) : std::string(1, BLOCKED);
                    const auto padding = content.size() < cell_width ? cell_width - content.size() : 0u;
                    top.append(padding / 2, ' ');
                    top += content;
                    top.append(padding - padding / 2, ' ');
                    top += c && east && c->is_linked(east) ? ' ' : V_WALL;
                    bottom += c && south && c->is_linked(south) ? horizontal_gap : horizontal_wall;
                    bottom += CORNER;
                }
                lines.push_back(std::move(top));
                lines.push_back(std::move(bottom));
            }
            return lines;
        };

        const int tiles_per_row = std::max(1, static_cast<int>(std::min(cols, levels)));
        std::string result;
        for (int first = 0; first < levels; first += tiles_per_row)
        {
            if (first > 0)
            {
                result += '\n';
            }

            std::vector<std::vector<std::string>> tiles;
            for (int level = first; level < std::min(first + tiles_per_row, static_cast<int>(levels)); ++level)
            {
                tiles.push_back(render_level(level));
            }

            for (std::size_t line = 0; line < tiles.front().size(); ++line)
            {
                for (std::size_t tile = 0; tile < tiles.size(); ++tile)
                {
                    if (tile > 0)
                    {
                        result += "  ";
                    }
                    result += tiles[tile][line];
                }
                result += '\n';
            }
        }
        return result;
    }

    // Construct an acceptable mask source string based on the given pattern.
    // The pattern is clamped to a rectangle (rows * cols <= pattern size). BLOCKED cells (case insensitive)
    // are extracted as a bit string; its longest repeated sequence seeds the RNG, which samples a bitfield
    // that is converted to rows joined by a literal "\\n" (no whitespace, safe for tokenized args).
    std::string string_utils::make_mask_source(const std::string& pattern) noexcept
    {
        if (pattern.empty())
        {
            return {};
        }

        const auto rows = std::max<
            std::size_t>(1, static_cast<std::size_t>(std::sqrt(static_cast<double>(pattern.size()))));
        const auto cols = pattern.size() / rows;

        std::string blocked_bits;
        blocked_bits.reserve(rows * cols);
        std::ranges::transform(pattern | std::views::take(rows * cols), std::back_inserter(blocked_bits),
                               [](const char c)
                               {
                                   return std::toupper(static_cast<unsigned char>(c)) == static_cast<char>(
                                              Barrier::BLOCKED)
                                              ? '1'
                                              : '0';
                               });

        // Longest repeated (possibly overlapping) sequence, capped for bounded cost
        std::string seed_seq{blocked_bits};
        const auto max_len = std::min<std::size_t>(blocked_bits.size() / 2, 64);
        for (auto len = max_len; len >= 1; --len)
        {
            std::unordered_set<std::string_view> seen;
            const std::string_view bits{blocked_bits};
            bool found = false;
            for (std::size_t i = 0; i + len <= bits.size(); ++i)
            {
                if (!seen.insert(bits.substr(i, len)).second)
                {
                    seed_seq = std::string{bits.substr(i, len)};
                    found = true;
                    break;
                }
            }
            if (found)
            {
                break;
            }
        }

        const randomizer rng{};
        rng.seed(std::string_view{seed_seq});

        const auto samples = rng.sample_int_n(0, 1, static_cast<int>(rows * cols));

        std::vector<bool> bitfield(rows * cols, false);
        for (std::size_t i = 0; i < bitfield.size() && i < samples.size(); ++i)
        {
            bitfield[i] = samples[i] != 0;
        }
        // A mask with no open cells cannot be used to build a maze
        if (std::ranges::none_of(bitfield, [](bool b)
        {
            return b;
        }))
        {
            bitfield.front() = true;
        }

        std::string result;
        result.reserve(rows * (cols + 2));
        for (std::size_t r = 0; r < rows; ++r)
        {
            if (r > 0)
            {
                result += "\\n";
            }
            for (std::size_t c = 0; c < cols; ++c)
            {
                result += bitfield[r * cols + c] ? '.' : static_cast<char>(Barrier::BLOCKED);
            }
        }
        return result;
    }
} // namespace mazes
