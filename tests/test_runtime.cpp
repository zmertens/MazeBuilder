#include <catch2/catch_test_macros.hpp>

#include <catch2/benchmark/catch_benchmark.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <ranges>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <tuple>
#include <vector>

#include <MazeBuilder/grid.h>
#include <MazeBuilder/lab.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/runtime_app.h>
#include <MazeBuilder/bytes.h>
#include <MazeBuilder/string_utils.h>
#include <MazeBuilder/progress.h>

#include "test_output_dir.h"

#include <fmt/format.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb/stb_image.h>
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#if defined(MAZE_BENCHMARK)

TEST_CASE("E2E benchmarking with runtime_app->apply", "[apply]")
{
    // No whitespace inside the JSON literal: apply() tokenizes on whitespace, which would split this into garbage tokens.
    static const std::string mask_src = mazes::string_utils::make_mask_source(
        std::string(200, 'X') + std::string(300, 'o') + std::string(200, 'x') + std::string(300, '.'));
    const std::string input = "--json=`["
        "{\"rows\":\"100\",\"columns\":\"101\",\"levels\":\"8\",\"seed\":\"3\",\"algo\":\"dfs\"},"
        "{\"rows\":\"100\",\"columns\":\"101\",\"levels\":\"4\",\"seed\":\"5\",\"algo\":\"binary_tree\"},"
        "{\"mask\":\"" +
        mask_src + R"(","distances":"[]","seed":"8","algo":"prims"}]`)";

    auto printer = [input](auto&& time, const auto iterations)
    {
        const double total_ms = mazes::progress<>::to_double_from_duration(time);
        fmt::print("Benchmark: runtime apply took {:.4f} milliseconds total for {} iterations ({:.6f} ms/apply)\n",
                   total_ms,
                   iterations,
                   total_ms / static_cast<double>(iterations));
    };

    constexpr auto ITERATIONS = 100;

    auto benchmark = [=](const auto& sv, auto iterations) -> void
    {
        std::ranges::for_each(std::views::iota(0, iterations), [sv](auto)
        {
            REQUIRE_FALSE(mazes::runtime_app::instance()->apply(sv).empty());
        });
    };

    const auto time = mazes::progress<>::duration(benchmark, input, ITERATIONS);
    printer(time, ITERATIONS);
}
#endif // MAZE_BENCHMARK

TEST_CASE(
    "E2E testing starting with apply"
    ,
    "[apply][obj,json,png]"
)
{
    std::shared_ptr<mazes::runtime_app> inst = mazes::runtime_app::instance();

    test_output_dir output_dir{"test_runtime_json_array"};
    test_output_dir output_dir2{"test_runtime_obj"};
    test_output_dir output_dir3{"test_runtime_png"};

    const std::filesystem::path output_path = output_dir.path / "test_runtime_output.obj";
    const std::filesystem::path output_path2 = output_dir3.path / "test_runtime_output.png";

    const auto first_output_path = (output_dir.path / "first.txt").generic_string();
    const auto second_output_path = (output_dir.path / "second.txt").generic_string();

    constexpr std::string_view input = "-r 100 -c 100 --levels=1 -s 3 -a dfs";
    const std::string input2 = "--json=`[{\"rows\":\"2\",\"columns\":\"3\",\"algo\":\"dfs\",\"output\":\"" +
        first_output_path + "\"},{\"rows\":\"4\",\"columns\":\"5\",\"algo\":\"sidewinder\",\"output\":\"" +
        second_output_path + "\"}]`";
    const std::string input3 = "-r 10 -c 12 --levels=1 -s 42 -a dfs -d -o " + output_path.string();

    std::string_view result = inst->apply(input);
    REQUIRE_FALSE(result.empty());

    const auto result2A = inst->apply(input2);

    REQUIRE_FALSE(result2A.empty());

    const std::string result2B{inst->apply(input2)};

    REQUIRE_FALSE(result2B.empty());

    const std::string_view result3 = inst->apply(input3);

    REQUIRE_FALSE(result3.empty());
}

TEST_CASE("Base64 output flag encodes supported text and OBJ output", "[apply][base64]")
{
    const auto app = mazes::runtime_app::instance();
    const std::string plain{app->apply("-r 3 -c 4 -s 7 -o stdout")};
    const std::string plain_obj{app->apply("-r 3 -c 4 -s 7 -o obj")};

    REQUIRE(app->apply("-r 3 -c 4 -s 7 -o stdout -b") == mazes::bytes::encode(plain));
    REQUIRE(app->apply("-r 3 -c 4 -s 7 -o text --base64") == mazes::bytes::encode(plain));
    REQUIRE(app->apply("-r 3 -c 4 -s 7 -o obj --base64") ==
        mazes::bytes::encode(plain_obj));
    REQUIRE(app->apply("--base64 --json=`{\"rows\":\"3\",\"columns\":\"4\",\"seed\":\"7\",\"output\":\"stdout\"}`") ==
        mazes::bytes::encode(plain));

    test_output_dir output_dir{"test_runtime_base64_text"};
    for (const std::string extension : {".txt", ".text", ".json", ".obj", ".unknown", ""})
    {
        const auto text_path = output_dir.path / ("encoded" + extension);
        auto encoded_path = text_path;
        encoded_path.replace_extension(".base64");
        const std::string expected = extension == ".obj" ? plain_obj : plain;
        const std::string result{app->apply("-r 3 -c 4 -s 7 -o " + text_path.string() + " -b")};
        REQUIRE(result == mazes::bytes::encode(expected));
        REQUIRE_FALSE(std::filesystem::exists(text_path));
        std::ifstream text_file{encoded_path, std::ios::binary};
        REQUIRE(text_file.is_open());
        const std::string encoded_file{std::istreambuf_iterator<char>{text_file}, std::istreambuf_iterator<char>{}};
        REQUIRE(encoded_file == result);
        REQUIRE(mazes::bytes::decode(encoded_file) == expected);
        text_file.close();
        REQUIRE(std::filesystem::remove(encoded_path));
    }
}

TEST_CASE("File output returns a status instead of maze content", "[apply][output]")
{
    const auto app = mazes::runtime_app::instance();
    test_output_dir output_dir{"test_runtime_file_status"};
    const std::string args = "-r 3 -c 4 -s 7 -a dfs -o ";

    for (const auto& [extension, format] :
         {std::pair{".txt", "text"}, std::pair{".obj", "obj"}})
    {
        const std::string expected{app->apply(args + format)};
        REQUIRE_FALSE(expected.empty());
        const auto path = output_dir.path / (std::string{"maze"} + extension);
        const std::string result{app->apply(args + path.string())};
        REQUIRE(result == "Successfully wrote maze to " + path.string());

        std::ifstream file{path};
        REQUIRE(file.is_open());
        const std::string contents{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
        REQUIRE(contents == expected);

        const auto missing_path = output_dir.path / "missing" / (std::string{"maze"} + extension);
        REQUIRE(app->apply(args + missing_path.string()).empty());
        REQUIRE_FALSE(std::filesystem::exists(missing_path));
    }
}

TEST_CASE("OBJ output stacks the actual maze levels", "[apply][obj][levels]")
{
    const auto app = mazes::runtime_app::instance();
    for (const auto& [rows, cols, levels] : {std::tuple{3, 4, 3}, std::tuple{1, 1, 3}, std::tuple{3, 4, 1}})
    {
        INFO("rows=" << rows << " cols=" << cols << " levels=" << levels);
        const auto args = fmt::format("-r {} -c {} -l {} -s 7 -a dfs -o OBJ", rows, cols, levels);
        const std::string output{app->apply(args)};
        REQUIRE(output.find(fmt::format("# rows={} columns={} levels={}", rows, cols, levels)) != std::string::npos);

        mazes::grid grid{static_cast<std::uint8_t>(rows), static_cast<std::uint8_t>(cols),
                         static_cast<std::uint8_t>(levels)};
        mazes::randomizer rng;
        rng.seed(7);
        REQUIRE(mazes::lab::dfs(grid.operations(), rng));

        using wall = std::tuple<int, int, int>;
        std::vector<std::set<wall>> expected(static_cast<std::size_t>(levels));
        for (int lv = 0; lv < levels; ++lv)
        {
            for (int row = 0; row < rows; ++row)
            {
                for (int col = 0; col < cols; ++col)
                {
                    const auto cell = grid.search(lv * rows * cols + row * cols + col);
                    REQUIRE(cell);
                    auto& walls = expected[static_cast<std::size_t>(lv)];
                    if (row == 0) walls.emplace(0, row, col);
                    if (col == 0) walls.emplace(1, col, row);
                    if (!cell->is_linked(grid.get_east(cell))) walls.emplace(1, col + 1, row);
                    if (!cell->is_linked(grid.get_south(cell))) walls.emplace(0, row + 1, col);
                }
            }
        }

        std::istringstream input{output};
        std::vector<std::array<float, 3>> vertices;
        std::string line;
        std::size_t faces = 0;
        while (std::getline(input, line))
        {
            if (line.starts_with("v "))
            {
                std::istringstream vertex{line.substr(2)};
                std::array<float, 3> point{};
                REQUIRE(static_cast<bool>(vertex >> point[0] >> point[1] >> point[2]));
                vertices.push_back(point);
            }
            else if (line.starts_with("f "))
            {
                std::istringstream face{line.substr(2)};
                std::size_t index = 0;
                for (int i = 0; i < 4; ++i)
                {
                    REQUIRE(static_cast<bool>(face >> index));
                    REQUIRE(index >= 1);
                    REQUIRE(index <= vertices.size());
                    REQUIRE((index - 1) / 8 == faces / 6);
                }
                ++faces;
            }
        }
        REQUIRE_FALSE(vertices.empty());
        REQUIRE(vertices.size() % 8 == 0);
        REQUIRE(faces == vertices.size() / 8 * 6);

        std::vector<std::set<wall>> actual(static_cast<std::size_t>(levels));
        for (std::size_t i = 0; i < vertices.size(); i += 8)
        {
            const auto& p = vertices[i];
            const auto lv = static_cast<int>(std::lround(p[1]));
            REQUIRE(lv >= 0);
            REQUIRE(lv < levels);
            for (std::size_t j = 0; j < 8; ++j)
            {
                const float y = static_cast<float>(lv + ((j == 2 || j == 3 || j == 6 || j == 7) ? 1 : 0));
                REQUIRE(vertices[i + j][1] == y);
            }
            const auto& opposite = vertices[i + 6];
            wall w;
            if (opposite[0] - p[0] > 0.9f)
            {
                w = {0, static_cast<int>(std::lround((p[2] + opposite[2]) / 2)),
                     static_cast<int>(std::lround(p[0]))};
            }
            else
            {
                w = {1, static_cast<int>(std::lround((p[0] + opposite[0]) / 2)),
                     static_cast<int>(std::lround(p[2]))};
            }
            REQUIRE(actual[static_cast<std::size_t>(lv)].insert(w).second);
        }
        REQUIRE(actual == expected);
        if (rows == 3 && levels == 3)
        {
            REQUIRE(expected[0] != expected[1]);
            REQUIRE(expected[1] != expected[2]);
        }
    }

    const std::string single{app->apply("-r 3 -c 4 -s 7 -a dfs -o obj")};
    REQUIRE(single == app->apply("-r 3 -c 4 -l 1 -s 7 -a dfs -o obj"));
}

TEST_CASE("Base64 files contain the original image format", "[apply][base64][image]")
{
    const auto app = mazes::runtime_app::instance();
    test_output_dir output_dir{"test_runtime_base64_images"};
    for (const std::string extension : {".png", ".jpg", ".jpeg", ".bmp", ".PNG"})
    {
        const auto plain_path = output_dir.path / ("plain" + extension);
        const auto image_path = output_dir.path / ("encoded" + extension);
        auto encoded_path = image_path;
        encoded_path.replace_extension(".base64");
        const std::string args = "-r 3 -c 4 -s 7 -a dfs -o ";

        REQUIRE_FALSE(app->apply(args + plain_path.string()).empty());
        std::ifstream plain_file{plain_path, std::ios::binary};
        REQUIRE(plain_file.is_open());
        const std::string image_bytes{std::istreambuf_iterator<char>{plain_file}, std::istreambuf_iterator<char>{}};
        REQUIRE(image_bytes.size() > 8);
        if (extension == ".jpg" || extension == ".jpeg")
        {
            REQUIRE(image_bytes.substr(0, 3) == std::string("\xff\xd8\xff", 3));
        }
        else if (extension == ".bmp")
        {
            REQUIRE(image_bytes.substr(0, 2) == "BM");
        }
        else
        {
            REQUIRE(image_bytes.substr(0, 8) == std::string("\x89PNG\r\n\x1a\n", 8));
        }

        const std::string result{app->apply(args + image_path.string() + " --base64")};
        REQUIRE_FALSE(result.empty());
        REQUIRE_FALSE(std::filesystem::exists(image_path));
        std::ifstream encoded_file{encoded_path, std::ios::binary};
        REQUIRE(encoded_file.is_open());
        const std::string encoded{std::istreambuf_iterator<char>{encoded_file}, std::istreambuf_iterator<char>{}};
        REQUIRE(encoded == result);
        const bool image_matches = mazes::bytes::decode(encoded) == image_bytes;
        INFO("Image extension: " << extension);
        REQUIRE(image_matches);
        encoded_file.close();
        REQUIRE(std::filesystem::remove(encoded_path));
    }
}

TEST_CASE("Image output tiles all maze levels", "[apply][image][levels]")
{
    const auto app = mazes::runtime_app::instance();
    test_output_dir output_dir{"test_runtime_image_levels"};
    const std::string args = "-r 2 -c 2 -l 3 -s 7 -a dfs -d [0:0] -o ";
    std::istringstream text{std::string{app->apply(args + "stdout")}};
    std::array<std::string, 11> lines;
    for (auto& line : lines)
    {
        REQUIRE(static_cast<bool>(std::getline(text, line)));
    }
    REQUIRE(lines[1].size() == 20);
    REQUIRE(lines[3].size() == 20);
    REQUIRE(lines[2].size() == 20);
    REQUIRE(lines[7].size() == 9);
    REQUIRE(lines[8].size() == 9);
    REQUIRE(lines[9].size() == 9);

    for (const std::string extension : {".png", ".jpg", ".jpeg", ".bmp", ".PNG"})
    {
        const auto image_path = output_dir.path / ("maze" + extension);
        REQUIRE_FALSE(app->apply(args + image_path.string()).empty());
        std::ifstream image_file{image_path, std::ios::binary};
        REQUIRE(image_file.is_open());
        const std::string bytes{std::istreambuf_iterator<char>{image_file}, std::istreambuf_iterator<char>{}};
        int width = 0, height = 0, channels = 0;
        const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
            stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()),
                                  &width, &height, &channels, 4), stbi_image_free};
        INFO("Image extension: " << extension);
        const bool image_loaded = pixels != nullptr;
        REQUIRE(image_loaded);
        REQUIRE(width == 60);
        REQUIRE(height == 60);
        const auto pixel = [&](const int x, const int y)
        {
            const auto* p = pixels.get() + (y * width + x) * 4;
            return std::array<int, 3>{p[0], p[1], p[2]};
        };
        for (const auto& [x, y] : {std::pair{8, 8}, std::pair{38, 8}, std::pair{8, 38}})
        {
            const auto floor = pixel(x, y);
            const auto wall = pixel(x - 7, y);
            REQUIRE(floor != wall);
        }
        if (extension == ".png" || extension == ".PNG" || extension == ".bmp")
        {
            REQUIRE(pixel(38, 38) == pixel(45, 45));
            REQUIRE(pixel(8, 8) == pixel(38, 8));
            REQUIRE(pixel(8, 8) == pixel(8, 38));
            REQUIRE(pixel(8, 8) != pixel(22, 8));
            int passages = 0, walls = 0;
            for (int level = 0; level < 3; ++level)
            {
                const int text_x = (level % 2) * 11;
                const int text_y = (level / 2) * 6;
                const int image_x = (level % 2) * 30;
                const int image_y = (level / 2) * 30;
                for (int cell = 0; cell < 2; ++cell)
                {
                    const bool east_open = lines[text_y + 1 + cell * 2][text_x + 4] == ' ';
                    const bool south_open = lines[text_y + 2][text_x + 1 + cell * 4] == ' ';
                    REQUIRE(pixel(image_x + 14, image_y + 8 + cell * 14) ==
                        (east_open ? pixel(image_x + 8, image_y + 8 + cell * 14) : pixel(1, 8)));
                    REQUIRE(pixel(image_x + 8 + cell * 14, image_y + 14) ==
                        (south_open ? pixel(image_x + 8 + cell * 14, image_y + 8) : pixel(1, 8)));
                    passages += static_cast<int>(east_open) + static_cast<int>(south_open);
                    walls += static_cast<int>(!east_open) + static_cast<int>(!south_open);
                }
            }
            REQUIRE(passages > 0);
            REQUIRE(walls > 0);
        }

        const std::string encoded{app->apply(args + image_path.string() + " -b")};
        const bool image_matches = mazes::bytes::decode(encoded) == bytes;
        REQUIRE(image_matches);
    }

    const std::string encoded{app->apply("-r 2 -c 2 -l 3 -s 7 -a dfs -d [0:0] -o PNG -b")};
    std::ifstream png_file{output_dir.path / "maze.png", std::ios::binary};
    const std::string png_bytes{std::istreambuf_iterator<char>{png_file}, std::istreambuf_iterator<char>{}};
    const bool stdout_matches = mazes::bytes::decode(encoded) == png_bytes;
    REQUIRE(stdout_matches);

    const std::string single{app->apply("-r 2 -c 2 -l 1 -s 7 -o PNG -b")};
    const bool single_matches = single == app->apply("-r 2 -c 2 -s 7 -o PNG -b");
    REQUIRE(single_matches);
    const auto single_bytes = mazes::bytes::decode(single);
    int width = 0, height = 0, channels = 0;
    REQUIRE(stbi_info_from_memory(reinterpret_cast<const stbi_uc*>(single_bytes.data()),
                                  static_cast<int>(single_bytes.size()), &width, &height, &channels));
    REQUIRE(width == 30);
    REQUIRE(height == 30);
}

TEST_CASE("Bare image formats return Base64 images without writing files", "[apply][base64][image]")
{
    const auto app = mazes::runtime_app::instance();
    test_output_dir output_dir{"test_runtime_base64_image_stdout"};
    struct restore_current_path
    {
        std::filesystem::path original = std::filesystem::current_path();
        ~restore_current_path() { std::filesystem::current_path(original); }
    } restore;
    std::filesystem::current_path(output_dir.path);

    for (const std::string format : {"png", "PNG", "jpg", "JPG", "jpeg", "JPEG", "bmp", "BMP"})
    {
        const auto image_path = output_dir.path / ("reference." + format);
        const std::string args = "-s 303 -a prims -r 64 -c 100 -d [:] -o ";
        REQUIRE_FALSE(app->apply(args + image_path.string()).empty());
        std::ifstream image_file{image_path, std::ios::binary};
        REQUIRE(image_file.is_open());
        const std::string expected{std::istreambuf_iterator<char>{image_file}, std::istreambuf_iterator<char>{}};
        REQUIRE(expected.size() > 8);

        const std::string encoded{app->apply(args + format + " -b")};
        REQUIRE_FALSE(encoded.empty());
        const bool image_matches = mazes::bytes::decode(encoded) == expected;
        INFO("Image format: " << format);
        REQUIRE(image_matches);
        REQUIRE_FALSE(std::filesystem::exists(format));
        REQUIRE_FALSE(std::filesystem::exists(format + ".base64"));
    }

    const std::string encoded{app->apply("-s 303 -a prims -r 64 -c 100 -b -o PNG -d [:]")};
    REQUIRE(mazes::bytes::decode(encoded).substr(0, 8) == std::string("\x89PNG\r\n\x1a\n", 8));
    REQUIRE_FALSE(std::filesystem::exists("PNG.base64"));

    const std::string json_encoded{app->apply(
        "--json=`{\"rows\":\"3\",\"columns\":\"4\",\"output\":\"PNG\",\"base64\":\"true\"}`")};
    REQUIRE(mazes::bytes::decode(json_encoded).substr(0, 8) == std::string("\x89PNG\r\n\x1a\n", 8));
    REQUIRE_FALSE(std::filesystem::exists("PNG.base64"));

    REQUIRE_FALSE(app->apply("-r 3 -c 4 -o PNG").empty());
    REQUIRE(std::filesystem::exists("PNG"));
}

TEST_CASE("Base64 output preserves an existing original file", "[apply][base64]")
{
    const auto app = mazes::runtime_app::instance();
    test_output_dir output_dir{"test_runtime_base64_existing"};
    const auto image_path = output_dir.path / "maze.png";
    {
        std::ofstream original{image_path, std::ios::binary};
        REQUIRE(original.is_open());
        original << "keep";
    }

    const std::string result{app->apply("-r 3 -c 4 -s 7 -o " + image_path.string() + " -b")};
    REQUIRE_FALSE(result.empty());
    std::ifstream original{image_path, std::ios::binary};
    REQUIRE(original.is_open());
    const std::string contents{std::istreambuf_iterator<char>{original}, std::istreambuf_iterator<char>{}};
    REQUIRE(contents == "keep");
    REQUIRE(std::filesystem::exists(output_dir.path / "maze.base64"));
}

TEST_CASE("JSON requests can write Base64 image files", "[apply][base64][image]")
{
    const auto app = mazes::runtime_app::instance();
    test_output_dir output_dir{"test_runtime_base64_json"};
    const auto image_path = output_dir.path / "maze.jpeg";
    const auto encoded_path = output_dir.path / "maze.base64";
    const std::string args = "--json=`{\"rows\":\"3\",\"columns\":\"4\",\"seed\":\"7\","
        "\"output\":\"" + image_path.generic_string() + "\",\"base64\":\"true\"}`";

    const std::string result{app->apply(args)};
    REQUIRE_FALSE(result.empty());
    REQUIRE_FALSE(std::filesystem::exists(image_path));
    std::ifstream file{encoded_path, std::ios::binary};
    REQUIRE(file.is_open());
    const std::string encoded{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    REQUIRE(encoded == result);
    REQUIRE(mazes::bytes::decode(encoded).substr(0, 3) == std::string("\xff\xd8\xff", 3));
}

TEST_CASE("A failed Base64 file write does not return a successful result", "[apply][base64]")
{
    const auto app = mazes::runtime_app::instance();
    test_output_dir output_dir{"test_runtime_base64_write_failure"};
    const auto image_path = output_dir.path / "missing" / "maze.png";
    REQUIRE(app->apply("-r 3 -c 4 -o " + image_path.string() + " -b").empty());
    REQUIRE_FALSE(std::filesystem::exists(image_path));
    REQUIRE_FALSE(std::filesystem::exists(output_dir.path / "missing" / "maze.base64"));
}
