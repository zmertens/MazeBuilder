// Maze state BST implementation and its C API (see maze_builder_wrapper.h)

#include "maze_state.h"
#include "maze_builder_wrapper.h"

#include <MazeBuilder/bytes.h>
#include <MazeBuilder/json_helper.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <iostream>
#include <limits>
#include <ostream>
#include <unordered_map>

namespace mazes::lua
{
    maze_state::maze_state(const base64_view b64, const double epoch, std::vector<std::size_t> action_ids)
        : m_epoch{epoch}, m_b64{b64}, m_action_ids{std::move(action_ids)}
    {
    }

    std::size_t maze_state::depth() const noexcept
    {
        std::size_t d{0};
        for (const auto* p = m_parent; p; p = p->m_parent) ++d;
        return d;
    }

    void maze_state::print(std::ostream& os) const
    {
        os << m_epoch << " in " << traits_cast<std::char_traits<char>>(b64()) << "\n";
    }

    std::size_t maze_state_tree::height() const
    {
        std::size_t h{0};
        walk(traversal::pre_order, [&h](const maze_state&, const std::size_t depth)
        {
            h = std::max(h, depth + 1);
        });
        return h;
    }

    std::size_t maze_state_tree::clear() noexcept
    {
        // Bottom-up, iterative: detach children before each node is destroyed
        std::size_t deleted{0};
        std::vector<std::unique_ptr<maze_state>> pending{};
        try
        {
            if (m_root) pending.push_back(std::move(m_root));
            while (!pending.empty())
            {
                auto node = std::move(pending.back());
                pending.pop_back();
                if (node->m_left) pending.push_back(std::move(node->m_left));
                if (node->m_right) pending.push_back(std::move(node->m_right));
                ++deleted;
            }
        }
        catch (...)
        {
            // Allocation failure while growing the stack: remaining nodes are released recursively
        }
        m_count = 0;
        ++m_revision;
        return deleted;
    }

    maze_state_tree::put_result maze_state_tree::put(const base64_view b64, const double epoch,
                                                     const std::span<const std::size_t> action_ids)
    {
        if (!is_base64(b64) || !std::isfinite(epoch)) return put_result::rejected;

        const state_key key{b64, epoch};
        maze_state* y{nullptr};
        auto* x = m_root.get();
        auto order = std::weak_ordering::equivalent;
        while (x)
        {
            y = x;
            order = key <=> x->key();
            if (order == 0)
            {
                x->set_action_ids(action_ids);
                ++m_revision;
                return put_result::replaced;
            }
            x = order < 0 ? x->left() : x->right();
        }

        auto z = std::make_unique<maze_state>(b64, epoch,
                                              std::vector<std::size_t>{action_ids.begin(), action_ids.end()});
        z->m_parent = y;
        if (!y)
            m_root = std::move(z);
        else if (order < 0)
            y->m_left = std::move(z);
        else
            y->m_right = std::move(z);

        ++m_count;
        ++m_revision;
        return put_result::inserted;
    }

    bool maze_state_tree::update(const state_key& key, const std::span<const std::size_t> action_ids)
    {
        auto* node = const_cast<maze_state*>(search(key));
        if (!node) return false;
        node->set_action_ids(action_ids);
        ++m_revision;
        return true;
    }

    const maze_state* maze_state_tree::search(const state_key& key) const noexcept
    {
        const auto* x = m_root.get();
        while (x)
        {
            const auto order = key <=> x->key();
            if (order == 0) return x;
            x = order < 0 ? x->left() : x->right();
        }
        return nullptr;
    }

    const maze_state* maze_state_tree::minimum(const maze_state* x) noexcept
    {
        if (x)
            while (x->left()) x = x->left();
        return x;
    }

    const maze_state* maze_state_tree::maximum(const maze_state* x) noexcept
    {
        if (x)
            while (x->right()) x = x->right();
        return x;
    }

    const maze_state* maze_state_tree::successor(const maze_state* x) noexcept
    {
        if (!x) return nullptr;
        if (x->right()) return minimum(x->right());
        const auto* y = x->parent();
        while (y && x == y->right())
        {
            x = y;
            y = y->parent();
        }
        return y;
    }

    const maze_state* maze_state_tree::predecessor(const maze_state* x) noexcept
    {
        if (!x) return nullptr;
        if (x->left()) return maximum(x->left());
        const auto* y = x->parent();
        while (y && x == y->left())
        {
            x = y;
            y = y->parent();
        }
        return y;
    }

    const maze_state* maze_state_tree::bound(const state_key& key, const bool greater,
                                             const bool inclusive) const noexcept
    {
        const maze_state* best{nullptr};
        const auto* x = m_root.get();
        while (x)
        {
            const auto order = key <=> x->key();
            if (order == 0 && inclusive) return x;
            if (greater)
            {
                if (order < 0)
                {
                    best = x;
                    x = x->left();
                }
                else
                {
                    x = x->right();
                }
            }
            else
            {
                if (order > 0)
                {
                    best = x;
                    x = x->right();
                }
                else
                {
                    x = x->left();
                }
            }
        }
        return best;
    }

    std::unique_ptr<maze_state>& maze_state_tree::slot_of(const maze_state* node) noexcept
    {
        auto* p = node->m_parent;
        if (!p) return m_root;
        return p->m_left.get() == node ? p->m_left : p->m_right;
    }

    std::unique_ptr<maze_state> maze_state_tree::transplant(const maze_state* u,
                                                            std::unique_ptr<maze_state> v) noexcept
    {
        // Replaces the subtree rooted at u with v; returns ownership of u
        auto& slot = slot_of(u);
        if (v) v->m_parent = u->m_parent;
        auto old = std::move(slot);
        slot = std::move(v);
        return old;
    }

    std::unique_ptr<maze_state> maze_state_tree::extract(const state_key& key)
    {
        auto* z = const_cast<maze_state*>(search(key));
        if (!z) return nullptr;

        std::unique_ptr<maze_state> owned_z{};
        if (!z->m_left)
        {
            owned_z = transplant(z, std::move(z->m_right));
        }
        else if (!z->m_right)
        {
            owned_z = transplant(z, std::move(z->m_left));
        }
        else
        {
            auto* y = const_cast<maze_state*>(minimum(z->right()));
            std::unique_ptr<maze_state> owned_y{};
            if (y->m_parent != z)
            {
                owned_y = transplant(y, std::move(y->m_right));
                owned_y->m_right = std::move(z->m_right);
                owned_y->m_right->m_parent = y;
            }
            else
            {
                owned_y = std::move(z->m_right);
            }
            owned_y->m_left = std::move(z->m_left);
            owned_y->m_left->m_parent = y;
            owned_z = transplant(z, std::move(owned_y));
        }

        owned_z->m_parent = nullptr;
        --m_count;
        ++m_revision;
        return owned_z;
    }

    namespace
    {
        std::string to_chars_str(const double d)
        {
            char buf[64]{};
            const auto n = std::snprintf(buf, sizeof(buf), "%.17g", d);
            return n > 0 ? std::string{buf, static_cast<std::size_t>(n)} : std::string{"0"};
        }

        bool parse_double(const std::string& s, double& out)
        {
            if (s.empty()) return false;
            char* end{nullptr};
            out = std::strtod(s.c_str(), &end);
            return end == s.c_str() + s.size() && std::isfinite(out);
        }

        bool parse_action_ids(std::string_view sv, std::vector<std::size_t>& out)
        {
            // json_helper hands nested arrays back as compact JSON text, e.g. "[1,2,3]"
            const auto is_space = [](const char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; };
            while (!sv.empty() && is_space(sv.front())) sv.remove_prefix(1);
            while (!sv.empty() && is_space(sv.back())) sv.remove_suffix(1);
            if (sv.size() < 2 || sv.front() != '[' || sv.back() != ']') return false;
            sv = sv.substr(1, sv.size() - 2);

            out.clear();
            while (!sv.empty())
            {
                while (!sv.empty() && (is_space(sv.front()) || sv.front() == ',')) sv.remove_prefix(1);
                if (sv.empty()) break;
                std::size_t value{};
                const auto [end, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);
                if (ec != std::errc{}) return false;
                out.push_back(value);
                sv.remove_prefix(static_cast<std::size_t>(end - sv.data()));
            }
            return true;
        }
    } // namespace

    std::string maze_state_tree::to_json(const int indent) const
    {
        std::vector<std::unordered_map<std::string, std::string>> rows{};
        rows.reserve(m_count);
        walk(traversal::pre_order, [&rows](const maze_state& s, const std::size_t depth)
        {
            std::string actions{"["};
            for (std::size_t i = 0; i < s.action_ids().size(); ++i)
            {
                if (i > 0) actions += ',';
                actions += std::to_string(s.action_ids()[i]);
            }
            actions += ']';

            // json_helper re-parses values as JSON: quote b64 so it always stays a string
            const auto b64 = traits_cast<std::char_traits<char>>(s.b64());
            std::string quoted{};
            quoted.reserve(b64.size() + 2);
            quoted.append(1, '"').append(b64).append(1, '"');

            rows.push_back({
                {"b64", std::move(quoted)},
                {"epoch", to_chars_str(s.epoch())},
                {"actions", std::move(actions)},
                {"depth", std::to_string(depth)},
            });
        });
        return json_helper::dump_s(rows, indent);
    }

    int maze_state_tree::from_json(const std::string& json)
    {
        std::vector<std::unordered_map<std::string, std::string>> rows{};
        if (!json_helper::from_array(json, rows)) return -1;
        if (rows.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return -1;

        struct record
        {
            std::string b64;
            double epoch;
            std::vector<std::size_t> actions;
        };
        std::vector<record> records{};
        records.reserve(rows.size());
        for (auto& row : rows)
        {
            record r{};
            const auto b64 = row.find("b64");
            const auto epoch = row.find("epoch");
            if (b64 == row.end() || epoch == row.end()) return -1;
            r.b64 = std::move(b64->second);
            if (!is_base64(traits_cast<base64_traits>(std::string_view{r.b64}))) return -1;
            if (!parse_double(epoch->second, r.epoch)) return -1;
            if (const auto actions = row.find("actions");
                actions != row.end() && !parse_action_ids(actions->second, r.actions))
                return -1;
            records.push_back(std::move(r));
        }

        for (const auto& r : records)
        {
            put(traits_cast<base64_traits>(std::string_view{r.b64}), r.epoch, r.actions);
        }
        return static_cast<int>(records.size());
    }
} // namespace mazes::lua

// ---------------------------------------------------------------------------
// C API
// ---------------------------------------------------------------------------

struct mb_state_tree
{
    mazes::lua::maze_state_tree tree{};
    // Holds the node removed by mb_tree_poll_* so its view stays valid until the next mutation
    std::unique_ptr<mazes::lua::maze_state> polled{};
    std::string json_cache{};
    std::uint64_t json_revision{std::numeric_limits<std::uint64_t>::max()};
    int json_indent{0};
};

namespace
{
    using mazes::lua::base64_traits;
    using mazes::lua::maze_state;
    using mazes::lua::state_key;
    using mazes::lua::traits_cast;

    state_key make_key(const char* b64, const double epoch) noexcept
    {
        return {traits_cast<base64_traits>(std::string_view{b64 ? b64 : ""}), epoch};
    }

    std::span<const std::size_t> make_ids(const std::size_t* ids, const std::size_t n) noexcept
    {
        return ids && n > 0 ? std::span<const std::size_t>{ids, n} : std::span<const std::size_t>{};
    }

    void fill_view(const maze_state& s, const std::size_t depth, mb_state_view* out) noexcept
    {
        if (!out) return;
        out->epoch = s.epoch();
        out->b64 = s.b64().data();
        out->b64_len = s.b64().size();
        out->action_ids = s.action_ids().data();
        out->action_count = s.action_ids().size();
        out->depth = depth;
    }

    bool emit(const maze_state* s, mb_state_view* out) noexcept
    {
        if (!s) return false;
        fill_view(*s, s->depth(), out);
        return true;
    }

    template <class Fn>
    auto guarded(Fn&& fn, decltype(fn()) fallback) noexcept -> decltype(fn())
    {
        try
        {
            return fn();
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << std::endl;
        }
        catch (...)
        {
        }
        return fallback;
    }
} // namespace

mb_state_tree* mb_tree_new(void) MAZE_NOEXCEPT
{
    return guarded([] { return new mb_state_tree{}; }, static_cast<mb_state_tree*>(nullptr));
}

void mb_tree_free(mb_state_tree* tree) MAZE_NOEXCEPT { delete tree; }

size_t mb_tree_size(const mb_state_tree* tree) MAZE_NOEXCEPT { return tree ? tree->tree.size() : 0; }

size_t mb_tree_height(const mb_state_tree* tree) MAZE_NOEXCEPT
{
    return tree ? guarded([tree] { return tree->tree.height(); }, std::size_t{0}) : 0;
}

size_t mb_tree_clear(mb_state_tree* tree) MAZE_NOEXCEPT
{
    if (!tree) return 0;
    tree->polled.reset();
    return tree->tree.clear();
}

int mb_tree_put(mb_state_tree* tree, const char* b64, const double epoch, const size_t* action_ids,
                const size_t action_count) MAZE_NOEXCEPT
{
    if (!tree || !b64) return -1;
    return guarded([&]
    {
        using result = mazes::lua::maze_state_tree::put_result;
        const auto key = make_key(b64, epoch);
        switch (tree->tree.put(key.b64, key.epoch, make_ids(action_ids, action_count)))
        {
        case result::inserted: return 1;
        case result::replaced: return 0;
        default: return -1;
        }
    }, -1);
}

bool mb_tree_update(mb_state_tree* tree, const char* b64, const double epoch, const size_t* action_ids,
                    const size_t action_count) MAZE_NOEXCEPT
{
    if (!tree || !b64) return false;
    return guarded([&] { return tree->tree.update(make_key(b64, epoch), make_ids(action_ids, action_count)); },
                   false);
}

bool mb_tree_remove(mb_state_tree* tree, const char* b64, const double epoch) MAZE_NOEXCEPT
{
    if (!tree || !b64) return false;
    return guarded([&] { return tree->tree.erase(make_key(b64, epoch)); }, false);
}

bool mb_tree_get(const mb_state_tree* tree, const char* b64, const double epoch, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && b64 && emit(tree->tree.search(make_key(b64, epoch)), out);
}

bool mb_tree_first(const mb_state_tree* tree, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && emit(tree->tree.minimum(), out);
}

bool mb_tree_last(const mb_state_tree* tree, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && emit(tree->tree.maximum(), out);
}

bool mb_tree_lower(const mb_state_tree* tree, const char* b64, const double epoch, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && b64 && emit(tree->tree.lower(make_key(b64, epoch)), out);
}

bool mb_tree_floor(const mb_state_tree* tree, const char* b64, const double epoch, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && b64 && emit(tree->tree.floor(make_key(b64, epoch)), out);
}

bool mb_tree_ceiling(const mb_state_tree* tree, const char* b64, const double epoch, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && b64 && emit(tree->tree.ceiling(make_key(b64, epoch)), out);
}

bool mb_tree_higher(const mb_state_tree* tree, const char* b64, const double epoch, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && b64 && emit(tree->tree.higher(make_key(b64, epoch)), out);
}

bool mb_tree_successor(const mb_state_tree* tree, const char* b64, const double epoch,
                       mb_state_view* out) MAZE_NOEXCEPT
{
    if (!tree || !b64) return false;
    const auto* node = tree->tree.search(make_key(b64, epoch));
    return node && emit(mazes::lua::maze_state_tree::successor(node), out);
}

bool mb_tree_predecessor(const mb_state_tree* tree, const char* b64, const double epoch,
                         mb_state_view* out) MAZE_NOEXCEPT
{
    if (!tree || !b64) return false;
    const auto* node = tree->tree.search(make_key(b64, epoch));
    return node && emit(mazes::lua::maze_state_tree::predecessor(node), out);
}

static bool poll(mb_state_tree* tree, const maze_state* target, mb_state_view* out) noexcept
{
    if (!tree || !target) return false;
    return guarded([&]
    {
        auto removed = tree->tree.extract(target->key());
        if (!removed) return false;
        tree->polled = std::move(removed);
        fill_view(*tree->polled, 0, out);
        return true;
    }, false);
}

bool mb_tree_poll_first(mb_state_tree* tree, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && poll(tree, tree->tree.minimum(), out);
}

bool mb_tree_poll_last(mb_state_tree* tree, mb_state_view* out) MAZE_NOEXCEPT
{
    return tree && poll(tree, tree->tree.maximum(), out);
}

size_t mb_tree_walk(const mb_state_tree* tree, const mb_traversal order, mb_state_view* out,
                    const size_t capacity) MAZE_NOEXCEPT
{
    if (!tree) return 0;
    if (!out || capacity == 0) return tree->tree.size();

    mazes::lua::traversal t{};
    switch (order)
    {
    case MB_PRE_ORDER: t = mazes::lua::traversal::pre_order; break;
    case MB_POST_ORDER: t = mazes::lua::traversal::post_order; break;
    case MB_IN_ORDER:
    default: t = mazes::lua::traversal::in_order; break;
    }

    std::size_t i{0};
    guarded([&]
    {
        tree->tree.walk(t, [&](const maze_state& s, const std::size_t depth)
        {
            fill_view(s, depth, out + i);
            return ++i < capacity;
        });
        return true;
    }, false);
    return tree->tree.size();
}

size_t mb_tree_range(const mb_state_tree* tree, const char* from_b64, const double from_epoch,
                     const bool from_inclusive, const char* to_b64, const double to_epoch,
                     const bool to_inclusive, mb_state_view* out, const size_t capacity) MAZE_NOEXCEPT
{
    if (!tree || !from_b64 || !to_b64) return 0;
    const auto lo = make_key(from_b64, from_epoch);
    const auto hi = make_key(to_b64, to_epoch);

    std::size_t matched{0};
    for (const auto* s = from_inclusive ? tree->tree.ceiling(lo) : tree->tree.higher(lo); s;
         s = mazes::lua::maze_state_tree::successor(s))
    {
        const auto order = s->key() <=> hi;
        if (order > 0 || (order == 0 && !to_inclusive)) break;
        if (out && matched < capacity) fill_view(*s, s->depth(), out + matched);
        ++matched;
    }
    return matched;
}

size_t mb_tree_to_json(mb_state_tree* tree, const int indent, char* buffer, const size_t capacity) MAZE_NOEXCEPT
{
    if (!tree) return 0;
    const bool ok = guarded([&]
    {
        if (tree->json_revision != tree->tree.revision() || tree->json_indent != indent)
        {
            tree->json_cache = tree->tree.to_json(indent);
            tree->json_revision = tree->tree.revision();
            tree->json_indent = indent;
        }
        return true;
    }, false);
    if (!ok) return 0;

    const auto len = tree->json_cache.size();
    if (buffer && capacity > len)
    {
        std::memcpy(buffer, tree->json_cache.data(), len);
        buffer[len] = '\0';
    }
    return len;
}

int mb_tree_from_json(mb_state_tree* tree, const char* json) MAZE_NOEXCEPT
{
    if (!tree || !json) return -1;
    return guarded([&] { return tree->tree.from_json(json); }, -1);
}

bool mb_state_is_base64(const char* b64) MAZE_NOEXCEPT
{
    return b64 && mazes::lua::is_base64(traits_cast<base64_traits>(std::string_view{b64}));
}

int mb_state_compare(const char* a_b64, const double a_epoch, const char* b_b64, const double b_epoch) MAZE_NOEXCEPT
{
    const auto order = make_key(a_b64, a_epoch) <=> make_key(b_b64, b_epoch);
    return order < 0 ? -1 : (order > 0 ? 1 : 0);
}

size_t mb_state_decode(const char* b64, char* buffer, const size_t capacity) MAZE_NOEXCEPT
{
    if (!mb_state_is_base64(b64)) return 0;
    return guarded([&]
    {
        const auto decoded = mazes::bytes::decode(b64);
        if (buffer && capacity > decoded.size())
        {
            std::memcpy(buffer, decoded.data(), decoded.size());
            buffer[decoded.size()] = '\0';
        }
        return decoded.size();
    }, std::size_t{0});
}
