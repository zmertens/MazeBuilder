#include <catch2/catch_test_macros.hpp>

#include <MazeBuilder/args.h>
#include <MazeBuilder/grid_interface.h>
#include <MazeBuilder/grid_operations.h>
#include <MazeBuilder/lab.h>
#include <MazeBuilder/mask.h>
#include <MazeBuilder/masked_grid.h>
#include <MazeBuilder/progress.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/string_utils.h>

#include "parsing_fixture.h"
#include "test_output_dir.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <memory>
#include <ranges>
#include <string>

#include <fmt/format.h>

using namespace mazes;
using namespace std;

#if defined(MAZE_BENCHMARK)

TEST_CASE("Masked grid creation benchmark", "[benchmark][masked_grid][stringify][mask]")
{
    constexpr auto ITERATIONS = 100;
    constexpr std::string_view pattern = "X....\n.XXX.\n.X...\n.XXX.\n....X";

    for (const auto repetitions : {10u, 20u, 40u})
    {
        const auto input = string_utils::ensure_mask_source(pattern, repetitions);
        const auto dimension = 5u * repetitions + 2u;
        const auto available = 16u * repetitions * repetitions;
        const auto blocked = dimension * dimension - available;
        CAPTURE(repetitions, dimension);

        const auto benchmark = [=](const std::string& source, const int iterations)
        {
            for (int iteration = 0; iteration < iterations; ++iteration)
            {
                masked_grid maze(mask::from_string(source));
                REQUIRE(maze.get_mask().rows() == dimension);
                REQUIRE(maze.get_mask().columns() == dimension);
                REQUIRE(maze.num_cells() == available);

                mazes::randomizer rng;
                rng.seed(42);
                REQUIRE(lab::binary_tree(maze.operations(), rng));

                const auto output = string_utils::stringify_grid(maze);
                REQUIRE(std::ranges::count(output, '\n') == 2u * dimension + 1u);
                REQUIRE(std::ranges::count(output, 'X') == blocked);
                REQUIRE(output.size() == (2u * dimension + 1u) * (4u * dimension + 2u));
            }
        };
        const auto time = mazes::progress<std::chrono::duration<double, std::milli>>::duration(
            benchmark, input, ITERATIONS);
        const double total_ms = time.count();
        fmt::println("Benchmark: masked grid {}x{} ({} available cells)", dimension, dimension, available);
        fmt::print("Benchmark: masked grid creation, carving and stringify took {:.4f} milliseconds total "
                   "for {} iterations ({:.6f} ms/iteration)\n",
                   total_ms,
                   ITERATIONS,
                   total_ms / static_cast<double>(ITERATIONS));
    }
}

#endif

TEST_CASE("Stringify mask", "[stringify][mask]")
{
    masked_grid maze(mask::from_string("X....\n.XXX.\n.X...\n.XXX.\n....X"));
    mazes::randomizer rng;
    rng.seed(42);
    REQUIRE(lab::binary_tree(maze.operations(), rng));

    const auto output = string_utils::stringify_grid(maze);
    REQUIRE(std::ranges::count(output, '\n') == 11);
    REQUIRE(std::ranges::count(output, 'X') == 9);
    REQUIRE(output.starts_with("+---+---+---+---+---+\n| X |               |\n"));
}


// ---------------------------------------------------------------------------
// Static type checks
// ---------------------------------------------------------------------------

TEST_CASE("Static Assert mask", "[mask static asserts]")
{
    STATIC_REQUIRE(std::is_constructible_v<mazes::mask, unsigned int, unsigned int>);
    STATIC_REQUIRE(std::is_destructible_v<mazes::mask>);
    STATIC_REQUIRE(std::is_copy_constructible_v<mazes::mask>);
    STATIC_REQUIRE(std::is_copy_assignable_v<mazes::mask>);
    STATIC_REQUIRE(std::is_move_constructible_v<mazes::mask>);
    STATIC_REQUIRE(std::is_move_assignable_v<mazes::mask>);
}

TEST_CASE("Static Assert masked_grid", "[masked_grid static asserts]")
{
    STATIC_REQUIRE(std::is_destructible_v<mazes::masked_grid>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<mazes::masked_grid>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<mazes::masked_grid>);
    STATIC_REQUIRE(std::is_move_constructible_v<mazes::masked_grid>);
    STATIC_REQUIRE(std::is_move_assignable_v<mazes::masked_grid>);
}

// ---------------------------------------------------------------------------
// Mask class tests
// ---------------------------------------------------------------------------

TEST_CASE("Mask initialization - all cells available", "[mask][init]")
{
    mask m(5u, 5u);

    REQUIRE(m.rows() == 5u);
    REQUIRE(m.columns() == 5u);
    REQUIRE(m.count() == 25);

    // All cells should be available
    for (unsigned int row = 0; row < 5u; ++row)
    {
        for (unsigned int col = 0; col < 5u; ++col)
        {
            REQUIRE(m(row, col));
        }
    }
}

TEST_CASE("Mask out-of-bounds access returns false", "[mask][bounds]")
{
    const mask m(3u, 3u);

    REQUIRE_FALSE(m(3u, 0u));
    REQUIRE_FALSE(m(0u, 3u));
    REQUIRE_FALSE(m(10u, 10u));
}

TEST_CASE("Mask set and get", "[mask][set]")
{
    mask m(5u, 5u);

    REQUIRE(m(1u, 1u));
    m.set(1u, 1u, false);
    REQUIRE_FALSE(m(1u, 1u));

    m.set(1u, 1u, true);
    REQUIRE(m(1u, 1u));
}

TEST_CASE("Mask count reflects blocked cells", "[mask][count]")
{
    mask m(4u, 4u);

    REQUIRE(m.count() == 16);

    m.set(0u, 0u, false);
    m.set(1u, 1u, false);
    m.set(2u, 2u, false);

    REQUIRE(m.count() == 13);
}

TEST_CASE("Mask random_location returns a valid cell", "[mask][random_location]")
{
    mask m(5u, 5u);

    // Block all cells except (2, 2)
    for (unsigned int row = 0; row < 5u; ++row)
    {
        for (unsigned int col = 0; col < 5u; ++col)
        {
            if (row != 2u || col != 2u)
            {
                m.set(row, col, false);
            }
        }
    }

    REQUIRE(m.count() == 1);

    mazes::randomizer rng;
    rng.seed(42);
    const auto [r, c] = m.random_location(rng);

    REQUIRE(r == 2u);
    REQUIRE(c == 2u);
}

TEST_CASE("Mask loaded from text file", "[mask][from_txt]")
{
    test_output_dir output_dir{"test_mask_output"};

    // Create mask.txt in the temporary directory
    // mask.txt contents:
    // X....
    // .XXX.
    // .X...
    // .XXX.
    // ....X
    //
    // Available cells: 5x5 = 25, blocked = 1+3+1+3+1 = 9, available = 16
    const std::string mask_content = "X....\n.XXX.\n.X...\n.XXX.\n....X\n";
    std::ofstream mask_file(output_dir.path / "mask.txt");
    mask_file << mask_content;
    mask_file.close();

    const mask m = mask::from_txt(std::string{(output_dir.path / "mask.txt").string()});

    REQUIRE(m.rows() == 5u);
    REQUIRE(m.columns() == 5u);

    // Top-left is blocked
    REQUIRE_FALSE(m(0u, 0u));

    // (0,1) is available
    REQUIRE(m(0u, 1u));

    // (1,1), (1,2), (1,3) are blocked
    REQUIRE_FALSE(m(1u, 1u));
    REQUIRE_FALSE(m(1u, 2u));
    REQUIRE_FALSE(m(1u, 3u));

    // Count should be 25 - 9 = 16
    REQUIRE(m.count() == 16);
}

TEST_CASE("Mask from_txt throws on missing file", "[mask][from_txt][error]")
{
    REQUIRE_THROWS_AS(mask::from_txt("nonexistent_mask_file.txt"), std::runtime_error);
}

TEST_CASE("Mask loaded from inline string", "[mask][from_string]")
{
    constexpr auto input = R"(X....\n.XXX.\n.X...\n.XXX.\n....X)";
    const mask m = mask::from_string(input);

    REQUIRE(m.rows() == 5u);
    REQUIRE(m.columns() == 5u);
    REQUIRE_FALSE(m(0u, 0u));
    REQUIRE(m(0u, 1u));
    REQUIRE_FALSE(m(1u, 1u));
    REQUIRE(m.count() == 16);
}

// ---------------------------------------------------------------------------
// Masked grid tests
// ---------------------------------------------------------------------------

TEST_CASE("Masked grid inherits from grid_interface", "[masked_grid][interface]")
{
    const mask m(5u, 5u);
    const auto mg = make_unique<masked_grid>(std::move(m));

    // Should be usable as grid_interface
    grid_interface* gi = mg.get();
    REQUIRE(gi != nullptr);
}

TEST_CASE("Masked grid dimensions match mask", "[masked_grid][dimensions]")
{
    const mask m(7u, 9u);
    const masked_grid mg(std::move(m));

    const auto [rows, cols, levels] = mg.operations().get_dimensions();
    REQUIRE(rows == 7u);
    REQUIRE(cols == 9u);
    REQUIRE(levels == 1u);
}

TEST_CASE("Masked grid num_cells returns mask count", "[masked_grid][num_cells]")
{
    mask m(5u, 5u);
    m.set(0u, 0u, false);
    m.set(1u, 1u, false);
    m.set(2u, 2u, false);
    // 25 - 3 = 22 available cells
    const int expected_count = m.count();
    REQUIRE(expected_count == 22);

    const masked_grid mg(std::move(m));
    REQUIRE(mg.num_cells() == 22);
}

TEST_CASE("Masked grid search returns nullptr for blocked cells", "[masked_grid][search]")
{
    mask m(5u, 5u);
    m.set(0u, 0u, false); // index 0 is blocked
    m.set(1u, 1u, false); // index 6 is blocked (1*5 + 1)

    const masked_grid mg(std::move(m));

    // Index 0 should be nullptr (blocked)
    REQUIRE(mg.search(0) == nullptr);

    // Index 6 should be nullptr (blocked)
    REQUIRE(mg.search(6) == nullptr);

    // Index 1 should be available
    REQUIRE(mg.search(1) != nullptr);

    // Index 5 should be available (row=1, col=0)
    REQUIRE(mg.search(5) != nullptr);
}

TEST_CASE("Masked grid blocked neighbors are not returned", "[masked_grid][neighbors]")
{
    // Create a mask where (0,1) is blocked - east neighbor of (0,0)
    mask m(3u, 3u);
    m.set(0u, 1u, false);

    const masked_grid mg(std::move(m));

    // Cell at (0,0) should not have an east neighbor
    const auto cell_0_0 = mg.search(0);
    REQUIRE(cell_0_0 != nullptr);

    const auto east_neighbor = mg.operations().get_east(cell_0_0);
    REQUIRE(east_neighbor == nullptr); // blocked by mask
}

TEST_CASE("Masked grid random_cell returns available cell", "[masked_grid][random_cell]")
{
    mask m(5u, 5u);

    // Block everything except center cell (2,2) - index = 2*5+2 = 12
    for (unsigned int row = 0; row < 5u; ++row)
    {
        for (unsigned int col = 0; col < 5u; ++col)
        {
            if (row != 2u || col != 2u)
            {
                m.set(row, col, false);
            }
        }
    }

    const masked_grid mg(std::move(m));
    mazes::randomizer rng;
    rng.seed(42);

    const auto cell = mg.random_cell(rng);
    REQUIRE(cell != nullptr);
    REQUIRE(mg.index_of(cell) == 12); // (2,2) in a 5x5 grid = index 12
    REQUIRE(cell->get_area() == mazes::cell::cell_area{std::uint8_t{2}, std::uint8_t{2}});
}

TEST_CASE("Masked grid get_mask returns the mask", "[masked_grid][get_mask]")
{
    mask m(4u, 4u);
    m.set(0u, 0u, false);
    const int original_count = m.count(); // 15

    const masked_grid mg(std::move(m));

    const auto& retrieved_mask = mg.get_mask();
    REQUIRE(retrieved_mask.rows() == 4u);
    REQUIRE(retrieved_mask.columns() == 4u);
    REQUIRE(retrieved_mask.count() == original_count);
    REQUIRE_FALSE(retrieved_mask(0u, 0u));
}

// ---------------------------------------------------------------------------
// Args parsing tests for --mask
// ---------------------------------------------------------------------------

TEST_CASE("Parsing handles --mask flag", "[args][mask]")
{
    test_support::parsing_fixture f;

    SECTION("Long form --mask")
    {
        REQUIRE(f.run("--mask mask.txt"));
        REQUIRE(f.parsed().get(args::MASK_WORD_STR).value() == "mask.txt");
    }

    SECTION("Short form -m")
    {
        REQUIRE(f.run("-m mask.txt"));
        REQUIRE(f.parsed().get(args::MASK_WORD_STR).value() == "mask.txt");
    }

    SECTION("Option form --mask=mask.txt")
    {
        REQUIRE(f.run("--mask=mask.txt"));
        REQUIRE(f.parsed().get(args::MASK_WORD_STR).value() == "mask.txt");
    }

    SECTION("Validation still applies for split --rows= form")
    {
        REQUIRE_FALSE(f.run("--rows= abc"));
    }
}

TEST_CASE("Mask combined with other options", "[args][mask][combined]")
{
    test_support::parsing_fixture f;

    REQUIRE(f.run("-m mask.txt -a dfs -r 10 -c 10"));
    REQUIRE(f.parsed().get(args::MASK_WORD_STR).value() == "mask.txt");
    REQUIRE(f.parsed().get(args::ALGO_ID_WORD_STR).value() == "dfs");
}
