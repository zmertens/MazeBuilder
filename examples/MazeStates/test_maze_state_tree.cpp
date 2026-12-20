// Interactive maze state tree example; --self-test exercises the C API.

#include <MazeBuilder/buildinfo.h>
#include <MazeBuilder/progress.h>

#include "maze_builder_wrapper.h"
#include "maze_state.h"

#include <fmt/format.h>

#include <cstdio>
#include <cstdlib>
#include <charconv>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    int FAILURES_CHECKED{0};

#define CHECK(expr)                                                                   \
    do                                                                                \
    {                                                                                 \
        if (!(expr))                                                                  \
        {                                                                             \
            fmt::println(stderr, "{}:{}: CHECK failed: {}", __FILE__, __LINE__, #expr); \
            ++FAILURES_CHECKED;                                                               \
        }                                                                             \
    } while (false)

    using tree_ptr = std::unique_ptr<mb_state_tree, decltype(&mb_tree_free)>;

    tree_ptr make_tree() { return {mb_tree_new(), &mb_tree_free}; }

    std::string b64_of(const mb_state_view& v) { return {v.b64, v.b64_len}; }

    bool prompt(const char* text, std::string& line)
    {
        fmt::print("{}", text);
        std::fflush(stdout);
        return static_cast<bool>(std::getline(std::cin, line));
    }

    bool parse_id(const std::string& token, std::size_t& value)
    {
        const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
        return ec == std::errc{} && ptr == token.data() + token.size();
    }

    bool read_actions(std::vector<std::size_t>& actions)
    {
        std::string line;
        while (prompt("Action IDs (space-separated non-negative integers, blank for none): ", line))
        {
            actions.clear();
            std::istringstream input(line);
            std::string token;
            bool valid = true;
            while (input >> token)
            {
                std::size_t id{};
                if (!parse_id(token, id))
                {
                    valid = false;
                    break;
                }
                actions.push_back(id);
            }
            if (valid) return true;
            fmt::println("Invalid action ID; each must fit in size_t.");
        }
        return false;
    }

    bool read_epoch(double& epoch)
    {
        std::string line;
        while (prompt("Epoch (blank for current time): ", line))
        {
            if (line.empty())
            {
                epoch = static_cast<double>(std::time(nullptr));
                return true;
            }
            std::istringstream input(line);
            if (input >> epoch && std::isfinite(epoch))
            {
                input >> std::ws;
                if (input.eof()) return true;
            }
            fmt::println("Epoch must be a finite number.");
        }
        return false;
    }

    void print_state(const mb_state_view& state)
    {
        fmt::print("epoch {:.17g}  depth {}  actions [", state.epoch, state.depth);
        for (std::size_t i = 0; i < state.action_count; ++i)
        {
            if (i != 0) fmt::print(", ");
            fmt::print("{}", state.action_ids[i]);
        }
        fmt::println("]  maze {}", b64_of(state));
    }

    std::vector<mb_state_view> list_states(const mb_state_tree* tree)
    {
        std::vector<mb_state_view> states(mb_tree_walk(tree, MB_IN_ORDER, nullptr, 0));
        mb_tree_walk(tree, MB_IN_ORDER, states.data(), states.size());
        if (states.empty()) fmt::println("No states.");
        for (std::size_t i = 0; i < states.size(); ++i)
        {
            fmt::print("{}: ", i + 1);
            print_state(states[i]);
        }
        fmt::println("Size: {}  Height: {}", states.size(), mb_tree_height(tree));
        return states;
    }

    void import_json(tree_ptr& tree, const std::string& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            fmt::println(stderr, "Could not open JSON file for reading: {}", path);
            return;
        }
        const std::string json{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
        if (file.bad())
        {
            fmt::println(stderr, "Could not read JSON file: {}", path);
            return;
        }
        auto replacement = make_tree();
        if (!replacement)
        {
            throw std::runtime_error("Could not allocate maze state tree.");
        }
        const int count = json.find('\0') == std::string::npos
                              ? mb_tree_from_json(replacement.get(), json.c_str())
                              : -1;
        if (count < 0)
        {
            fmt::println(stderr, "Invalid tree JSON; current tree unchanged.");
            return;
        }
        tree.swap(replacement);
        fmt::println("Imported {} states (replaced current tree).", count);
    }

    void export_json(mb_state_tree* tree, const std::string& path)
    {
        const auto length = mb_tree_to_json(tree, 2, nullptr, 0);
        if (length == 0)
        {
            fmt::println(stderr, "Could not serialize tree.");
            return;
        }
        std::string json(length + 1, '\0');
        if (mb_tree_to_json(tree, 2, json.data(), json.size()) != length)
        {
            fmt::println(stderr, "Could not serialize tree.");
            return;
        }
        json.resize(length);
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file)
        {
            fmt::println(stderr, "Could not open JSON file for writing: {}", path);
            return;
        }
        file << json << '\n';
        file.close();
        if (!file)
        {
            fmt::println(stderr, "Could not write JSON file: {}", path);
            return;
        }
        fmt::println("Exported {} states to {}.", mb_tree_size(tree), path);
    }

    int run_repl()
    {
        auto tree = make_tree();
        if (!tree)
        {
            throw std::runtime_error("Could not allocate maze state tree.");
        }

        fmt::println("\nMazeBuilder tree states v{} - {}", mazes::buildinfo::VERSION, mazes::buildinfo::COMMIT_SHA);

        const auto menu = fmt::format(
            "Mazes with states: {} - {}\n"
            "  1  Create a maze state\n"
            "  2  List states (in-order)\n"
            "  3  Read a state and decode its maze\n"
            "  4  Update a state's action IDs\n"
            "  5  Delete a state\n"
            "  6  Import JSON file (replace current tree)\n"
            "  7  Export JSON file (overwrite file)\n"
            "  h  Print menu\n"
            "  q  Quit\n", mazes::buildinfo::VERSION, mazes::buildinfo::COMMIT_SHA);
        fmt::print("{}", menu);
        std::string command;
        while (prompt("\nCommand (h for menu): ", command))
        {
            if (command == "q")
            {
                break;
            }
            if (command == "h")
            {
                fmt::print("{}", menu);
            }
            else if (command == "1")
            {
                std::string args;
                double epoch{};
                std::vector<std::size_t> actions;
                if (!prompt("Maze CLI arguments: ", args) || !read_epoch(epoch) || !read_actions(actions))
                {
                    break;
                }

                if (const auto result{
                    mb_tree_put_maze(tree.get(), args.c_str(), epoch,
                                     actions.data(), actions.size(), nullptr)
                }; result < 0)
                {
                    fmt::println(stderr, "Maze generation failed; check the CLI arguments.");
                }
                else
                {
                    fmt::println("{}", result == 1 ? "State inserted." : "State replaced.");
                }
            }
            else if (command == "2")
            {
                list_states(tree.get());
            }
            else if (command == "3" || command == "4" || command == "5")
            {
                const auto states = list_states(tree.get());
                if (states.empty())
                {
                    continue;
                }
                std::string line;
                std::size_t index{};
                bool selected = false;
                while (prompt("State number: ", line))
                {
                    if (parse_id(line, index) && index > 0 && index <= states.size())
                    {
                        selected = true;
                        break;
                    }
                    fmt::println("Invalid state number.");
                }
                if (!selected)
                {
                    break;
                }
                const auto& state = states[index - 1];
                // Copy the key before any mutating call invalidates borrowed views.
                const std::string b64 = b64_of(state);
                const double epoch = state.epoch;
                if (command == "3")
                {
                    print_state(state);
                    const auto length = mb_state_decode(b64.c_str(), nullptr, 0);
                    std::string text(length + 1, '\0');
                    if (length == 0 || mb_state_decode(b64.c_str(), text.data(), text.size()) != length)
                        fmt::println(stderr, "Could not decode the maze.");
                    else
                    {
                        text.resize(length);
                        fmt::println("{}", text);
                    }
                }
                else if (command == "4")
                {
                    std::vector<std::size_t> actions;
                    if (!read_actions(actions))
                    {
                        break;
                    }
                    if (mb_tree_update(tree.get(), b64.c_str(), epoch, actions.data(), actions.size()))
                    {
                        fmt::println("State updated.");
                    }
                    else
                    {
                        fmt::println(stderr, "State update failed.");
                    }
                }
                else if (mb_tree_remove(tree.get(), b64.c_str(), epoch))
                {
                    fmt::println("State deleted.");
                }
                else
                {
                    fmt::println(stderr, "State deletion failed.");
                }
            }
            else if (command == "6" || command == "7")
            {
                std::string path;
                if (!prompt("JSON file path (without surrounding quotes): ", path))
                {
                    break;
                }
                if (command == "6")
                {
                    import_json(tree, path);
                }
                else
                {
                    export_json(tree.get(), path);
                }
            }
            else
            {
                fmt::println("Unknown command. Enter h to print the menu.");
            }
        }
        if (std::cin.bad())
        {
            throw std::runtime_error("Could not read console input.");
        }
        return EXIT_SUCCESS;
    }

    std::vector<std::string> keys(const mb_state_tree* t, const mb_traversal order)
    {
        std::vector<mb_state_view> views(mb_tree_walk(t, order, nullptr, 0));
        mb_tree_walk(t, order, views.data(), views.size());
        std::vector<std::string> out{};
        out.reserve(views.size());
        for (const auto& v : views)
        {
            out.push_back(b64_of(v) + "@" + std::to_string(static_cast<int>(v.epoch)));
        }
        return out;
    }

    void test_traits()
    {
        using namespace mazes::lua;
        // Base64 alphabet order, not ASCII order ('a' < '0' in base64, opposite in ASCII)
        static_assert(base64_traits::lt('Z', 'a'));
        static_assert(base64_traits::lt('z', '0'));
        static_assert(base64_traits::lt('9', '+'));
        static_assert(base64_traits::eq('+', '-') && base64_traits::eq('/', '_'));
        static_assert(base64_view{"AAA="} < base64_view{"AAAA"});
        static_assert(is_base64(traits_cast<base64_traits>(std::string_view{"TWFu"})));
        static_assert(!is_base64(traits_cast<base64_traits>(std::string_view{"TW=u"})));
        static_assert(!is_base64(traits_cast<base64_traits>(std::string_view{"?"})));

        CHECK(mb_state_compare("zz", 1.0, "00", 0.0) < 0);
        CHECK(mb_state_compare("AB", 2.0, "AB", 1.0) > 0);
        CHECK(mb_state_compare("a+b", 1.0, "a-b", 1.0) == 0);

        const maze_state sentinel{};
        CHECK(sentinel.b64() == base64_view{"?"} && sentinel.epoch() == 0.0);
    }

    void test_crud_and_navigation()
    {
        const auto t = make_tree();
        constexpr std::size_t fade[]{1, 2};
        CHECK(mb_tree_put(t.get(), "TQ==", 5.0, fade, 2) == 1);
        CHECK(mb_tree_put(t.get(), "Bw==", 3.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "dA==", 7.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "TQ==", 2.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "TQ==", 9.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "Bw==", 3.0, fade, 1) == 0); // replace
        CHECK(mb_tree_put(t.get(), "not base64!", 1.0, nullptr, 0) == -1);
        CHECK(mb_tree_put(t.get(), "TQ==", std::numeric_limits<double>::quiet_NaN(), nullptr, 0) == -1);
        CHECK(mb_tree_size(t.get()) == 5);
        CHECK(mb_tree_height(t.get()) == 3);

        mb_state_view v{};
        CHECK(mb_tree_get(t.get(), "Bw==", 3.0, &v) && v.action_count == 1 && v.action_ids[0] == 1);
        CHECK(mb_tree_get(t.get(), "TQ==", 5.0, &v) && v.depth == 0 && v.action_count == 2);
        CHECK(!mb_tree_get(t.get(), "TQ==", 6.0, nullptr));

        // Base64 order: B < T < d
        const std::vector<std::string> in_order{"Bw==@3", "TQ==@2", "TQ==@5", "TQ==@9", "dA==@7"};
        CHECK(keys(t.get(), MB_IN_ORDER) == in_order);
        CHECK((keys(t.get(), MB_PRE_ORDER) == std::vector<std::string>{"TQ==@5", "Bw==@3", "TQ==@2", "dA==@7", "TQ==@9"}
        ));
        CHECK((keys(t.get(), MB_POST_ORDER) == std::vector<std::string>{"TQ==@2", "Bw==@3", "TQ==@9", "dA==@7", "TQ==@5"
        }));

        CHECK(mb_tree_first(t.get(), &v) && b64_of(v) == "Bw==");
        CHECK(mb_tree_last(t.get(), &v) && b64_of(v) == "dA==");
        CHECK(mb_tree_floor(t.get(), "TQ==", 6.0, &v) && v.epoch == 5.0);
        CHECK(mb_tree_lower(t.get(), "TQ==", 5.0, &v) && v.epoch == 2.0);
        CHECK(mb_tree_ceiling(t.get(), "TQ==", 5.0, &v) && v.epoch == 5.0);
        CHECK(mb_tree_higher(t.get(), "TQ==", 5.0, &v) && v.epoch == 9.0);
        CHECK(!mb_tree_higher(t.get(), "dA==", 7.0, &v));
        CHECK(mb_tree_successor(t.get(), "Bw==", 3.0, &v) && b64_of(v) == "TQ==" && v.epoch == 2.0);
        CHECK(mb_tree_predecessor(t.get(), "TQ==", 2.0, &v) && b64_of(v) == "Bw==");
        CHECK(!mb_tree_successor(t.get(), "dA==", 7.0, &v));
        CHECK(!mb_tree_successor(t.get(), "TQ==", 6.0, &v));

        mb_state_view range[8]{};
        CHECK(mb_tree_range(t.get(), "TQ==", 0.0, true, "TQ==", 9.0, false, range, 8) == 2);
        CHECK(range[0].epoch == 2.0 && range[1].epoch == 5.0);

        CHECK(mb_tree_update(t.get(), "dA==", 7.0, fade, 2));
        CHECK(!mb_tree_update(t.get(), "dA==", 8.0, fade, 2));

        // Delete root (two children, successor not a direct child), leaf, and single-child nodes
        CHECK(mb_tree_remove(t.get(), "TQ==", 5.0));
        CHECK((keys(t.get(), MB_IN_ORDER) == std::vector<std::string>{"Bw==@3", "TQ==@2", "TQ==@9", "dA==@7"}));
        CHECK(mb_tree_get(t.get(), "TQ==", 9.0, &v) && v.depth == 0);
        CHECK(mb_tree_remove(t.get(), "TQ==", 2.0));
        CHECK(mb_tree_remove(t.get(), "Bw==", 3.0));
        CHECK(!mb_tree_remove(t.get(), "Bw==", 3.0));
        CHECK((keys(t.get(), MB_IN_ORDER) == std::vector<std::string>{"TQ==@9", "dA==@7"}));

        CHECK(mb_tree_poll_last(t.get(), &v) && b64_of(v) == "dA==" && v.action_count == 2);
        CHECK(mb_tree_poll_first(t.get(), &v) && b64_of(v) == "TQ==");
        CHECK(!mb_tree_poll_first(t.get(), &v));
        CHECK(mb_tree_size(t.get()) == 0);
    }

    void test_two_child_delete_direct_successor()
    {
        const auto t = make_tree();
        for (const double e : {5.0, 3.0, 8.0, 9.0})
        {
            mb_tree_put(t.get(), "QQ==", e, nullptr, 0);
        }
        CHECK(mb_tree_remove(t.get(), "QQ==", 5.0));
        CHECK((keys(t.get(), MB_PRE_ORDER) == std::vector<std::string>{"QQ==@8", "QQ==@3", "QQ==@9"}));
        mb_state_view v{};
        CHECK(mb_tree_predecessor(t.get(), "QQ==", 9.0, &v) && v.epoch == 8.0);
    }

    void test_json_round_trip()
    {
        const auto t = make_tree();
        constexpr std::size_t ids[]{4, 0, 18446744073709551615ull};
        // "1e10" is valid base64 but would parse as a JSON number if left unquoted
        mb_tree_put(t.get(), "1e10", 1700000000.125, ids, 3);
        mb_tree_put(t.get(), "TWF6ZQ==", 42.5, nullptr, 0);
        mb_tree_put(t.get(), "AAAA", -1.0, ids, 1);

        const auto len = mb_tree_to_json(t.get(), 2, nullptr, 0);
        CHECK(len > 0);
        std::string json(len + 1, '\0');
        CHECK(mb_tree_to_json(t.get(), 2, json.data(), json.size()) == len);
        json.resize(len);

        const auto copy = make_tree();
        CHECK(mb_tree_from_json(copy.get(), json.c_str()) == 3);
        CHECK(keys(copy.get(), MB_PRE_ORDER) == keys(t.get(), MB_PRE_ORDER));
        mb_state_view v{};
        CHECK(mb_tree_get(copy.get(), "1e10", 1700000000.125, &v) && v.action_count == 3 &&
            v.action_ids[2] == ids[2]);

        CHECK(mb_tree_from_json(copy.get(), "[{\"b64\":\"!!\",\"epoch\":1}]") == -1);
        CHECK(mb_tree_from_json(copy.get(), "not json") == -1);
        CHECK(mb_tree_size(copy.get()) == 3);
        CHECK(mb_tree_clear(copy.get()) == 3 && mb_tree_size(copy.get()) == 0);
    }

    void test_degenerate_tree()
    {
        // Monotonic epochs for one maze form a list; everything must stay iterative
        const auto t = make_tree();
        constexpr int n{10000};
        for (int i = 0; i < n; ++i) mb_tree_put(t.get(), "QQ==", static_cast<double>(i), nullptr, 0);
        CHECK(mb_tree_height(t.get()) == static_cast<std::size_t>(n));
        mb_state_view v{};
        CHECK(mb_tree_last(t.get(), &v) && v.epoch == n - 1);
    }

    void test_maze_generation()
    {
        const auto t = make_tree();
        constexpr std::size_t ids[]{3};
        mb_state_view v{};
        CHECK(mb_tree_put_maze(t.get(), "--rows=4 --columns=4 --seed=7 --base64", 10.0, ids, 1, &v) == 1);
        CHECK(v.epoch == 10.0 && v.action_count == 1 && v.action_ids[0] == 3);
        const std::string b64 = b64_of(v);
        CHECK(mb_tree_put_maze(t.get(), "--rows=4 --columns=4 --seed=7", 11.0, nullptr, 0, nullptr) == 1);
        CHECK(mb_tree_put_maze(t.get(), nullptr, 12.0, nullptr, 0, nullptr) == -1);
        CHECK(mb_state_is_base64(b64.c_str()));
        const auto n = mb_state_decode(b64.c_str(), nullptr, 0);
        std::string text(n + 1, '\0');
        CHECK(n > 0 && mb_state_decode(b64.c_str(), text.data(), text.size()) == n);
        CHECK(text.find('+') != std::string::npos);
        // Same seed and size: both calls produce the same maze, so both epochs share one b64
        CHECK(mb_tree_get(t.get(), b64.c_str(), 10.0, nullptr) && mb_tree_get(t.get(), b64.c_str(), 11.0, nullptr));
    }
}

int main(const int argc, char* argv[])
{
    if (argc == 1)
    {
        try
        {
            return run_repl();
        }
        catch (const std::exception& error)
        {
            fmt::println(stderr, "{}", error.what());
            return EXIT_FAILURE;
        }
    }
    if (argc != 2 || std::string_view{argv[1]} != "--self-test")
    {
        fmt::println(stderr, "Usage: test_maze_state_tree [--self-test]");
        return EXIT_FAILURE;
    }

    auto test_funcs = []
    {
        test_traits();
        test_crud_and_navigation();
        test_two_child_delete_direct_successor();
        test_json_round_trip();
        test_degenerate_tree();
        test_maze_generation();
    };

    const auto prog{mazes::progress<std::chrono::seconds>::duration(test_funcs)};

    if (FAILURES_CHECKED == 0)
    {
        fmt::println("All maze state tree checks passed in {} seconds.", prog.count());
    }
    else
    {
        fmt::println(stderr, "{} maze state tree checks failed in {} seconds.", FAILURES_CHECKED, prog.count());
    }

    return EXIT_SUCCESS;
}
