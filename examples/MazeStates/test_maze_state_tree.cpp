// Exercises the maze state tree C API (the same calls the Lua FFI module makes)

#include "maze_builder_wrapper.h"
#include "maze_state.h"

#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{
    int failures{0};

#define CHECK(expr)                                                                   \
    do                                                                                \
    {                                                                                 \
        if (!(expr))                                                                  \
        {                                                                             \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                               \
        }                                                                             \
    } while (false)

    using tree_ptr = std::unique_ptr<mb_state_tree, decltype(&mb_tree_free)>;

    tree_ptr make_tree() { return {mb_tree_new(), &mb_tree_free}; }

    std::string b64_of(const mb_state_view& v) { return {v.b64, v.b64_len}; }

    std::vector<std::string> keys(const mb_state_tree* t, const mb_traversal order)
    {
        std::vector<mb_state_view> views(mb_tree_walk(t, order, nullptr, 0));
        mb_tree_walk(t, order, views.data(), views.size());
        std::vector<std::string> out{};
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
        auto t = make_tree();
        const std::size_t fade[]{1, 2};
        CHECK(mb_tree_put(t.get(), "TQ==", 5.0, fade, 2) == 1);
        CHECK(mb_tree_put(t.get(), "Bw==", 3.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "dA==", 7.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "TQ==", 2.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "TQ==", 9.0, nullptr, 0) == 1);
        CHECK(mb_tree_put(t.get(), "Bw==", 3.0, fade, 1) == 0);  // replace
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
        CHECK((keys(t.get(), MB_PRE_ORDER) == std::vector<std::string>{"TQ==@5", "Bw==@3", "TQ==@2", "dA==@7", "TQ==@9"}));
        CHECK((keys(t.get(), MB_POST_ORDER) == std::vector<std::string>{"TQ==@2", "Bw==@3", "TQ==@9", "dA==@7", "TQ==@5"}));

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
        auto t = make_tree();
        for (const double e : {5.0, 3.0, 8.0, 9.0}) mb_tree_put(t.get(), "QQ==", e, nullptr, 0);
        CHECK(mb_tree_remove(t.get(), "QQ==", 5.0));
        CHECK((keys(t.get(), MB_PRE_ORDER) == std::vector<std::string>{"QQ==@8", "QQ==@3", "QQ==@9"}));
        mb_state_view v{};
        CHECK(mb_tree_predecessor(t.get(), "QQ==", 9.0, &v) && v.epoch == 8.0);
    }

    void test_json_round_trip()
    {
        auto t = make_tree();
        const std::size_t ids[]{4, 0, 18446744073709551615ull};
        // "1e10" is valid base64 but would parse as a JSON number if left unquoted
        mb_tree_put(t.get(), "1e10", 1700000000.125, ids, 3);
        mb_tree_put(t.get(), "TWF6ZQ==", 42.5, nullptr, 0);
        mb_tree_put(t.get(), "AAAA", -1.0, ids, 1);

        const auto len = mb_tree_to_json(t.get(), 2, nullptr, 0);
        CHECK(len > 0);
        std::string json(len + 1, '\0');
        CHECK(mb_tree_to_json(t.get(), 2, json.data(), json.size()) == len);
        json.resize(len);

        auto copy = make_tree();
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
        auto t = make_tree();
        constexpr int n{10000};
        for (int i = 0; i < n; ++i) mb_tree_put(t.get(), "QQ==", static_cast<double>(i), nullptr, 0);
        CHECK(mb_tree_height(t.get()) == static_cast<std::size_t>(n));
        mb_state_view v{};
        CHECK(mb_tree_last(t.get(), &v) && v.epoch == n - 1);
    }

    void test_maze_generation()
    {
        auto t = make_tree();
        const std::size_t ids[]{3};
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

int main()
{
    test_traits();
    test_crud_and_navigation();
    test_two_child_delete_direct_successor();
    test_json_round_trip();
    test_degenerate_tree();
    test_maze_generation();
    if (failures == 0) std::puts("All maze state tree checks passed");
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
