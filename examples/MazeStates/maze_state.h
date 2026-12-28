// C++20 internals for the TreeMap-style maze state API exposed by maze_builder_wrapper.h

#pragma once

#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

/// @file maze_state.h
/// @brief Binary search tree of maze states keyed by (base64 maze, epoch timestamp)
namespace mazes::lua
{
    /// @brief Character traits that order characters by their base64 alphabet index
    /// @details Ordering is A-Z < a-z < 0-9 < '+' < '/', with '=' padding sorting first.
    ///          URL-safe '-' and '_' are equivalent to '+' and '/' respectively.
    ///          Characters outside of the alphabet sort after it by their byte value.
    struct base64_traits : std::char_traits<char>
    {
        using comparison_category = std::weak_ordering;

        static constexpr int rank(const char_type c) noexcept
        {
            if (c >= 'A' && c <= 'Z') return c - 'A';
            if (c >= 'a' && c <= 'z') return c - 'a' + 26;
            if (c >= '0' && c <= '9') return c - '0' + 52;
            if (c == '+' || c == '-') return 62;
            if (c == '/' || c == '_') return 63;
            if (c == '=') return -1;
            return 64 + static_cast<unsigned char>(c);
        }

        static constexpr bool is_alphabet(const char_type c) noexcept
        {
            const auto r = rank(c);
            return r >= -1 && r < 64;
        }

        static constexpr bool eq(const char_type a, const char_type b) noexcept { return rank(a) == rank(b); }

        static constexpr bool lt(const char_type a, const char_type b) noexcept { return rank(a) < rank(b); }

        static constexpr int compare(const char_type* a, const char_type* b, std::size_t n) noexcept
        {
            for (; n > 0; --n, ++a, ++b)
            {
                if (lt(*a, *b)) return -1;
                if (lt(*b, *a)) return 1;
            }
            return 0;
        }

        static constexpr const char_type* find(const char_type* p, std::size_t n, const char_type& c) noexcept
        {
            for (; n > 0; --n, ++p)
            {
                if (eq(*p, c)) return p;
            }
            return nullptr;
        }
    };

    using base64_str = std::basic_string<char, base64_traits>;
    using base64_view = std::basic_string_view<char, base64_traits>;

    template <class DstTraits, class CharT, class SrcTraits>
    constexpr std::basic_string_view<CharT, DstTraits>
    traits_cast(const std::basic_string_view<CharT, SrcTraits> src) noexcept
    {
        return {src.data(), src.size()};
    }

    /// @brief True if sv is non-empty base64 (standard or URL-safe) with at most two trailing '=' pads
    constexpr bool is_base64(const base64_view sv) noexcept
    {
        if (sv.empty()) return false;
        std::size_t pads{0};
        for (const char c : sv)
        {
            if (!base64_traits::is_alphabet(c)) return false;
            if (c == '=')
            {
                ++pads;
            }
            else if (pads > 0)
            {
                return false;
            }
        }
        return pads <= 2 && pads < sv.size();
    }

    /// @brief Composite BST key: base64 maze first, then epoch timestamp
    struct state_key
    {
        base64_view b64;
        double epoch{0.0};

        friend std::weak_ordering operator<=>(const state_key& a, const state_key& b) noexcept
        {
            if (const auto c = a.b64 <=> b.b64; c != 0) return c;
            return std::weak_order(a.epoch, b.epoch);
        }

        friend bool operator==(const state_key& a, const state_key& b) noexcept
        {
            return (a <=> b) == 0;
        }
    };

    enum class traversal : std::uint8_t { in_order, pre_order, post_order };

    /// @brief BST node: a maze (base64) captured at an epoch, plus game action ids (e.g. transitions)
    class maze_state
    {
    public:
        maze_state() = default;
        maze_state(base64_view b64, double epoch, std::vector<std::size_t> action_ids = {});

        maze_state(const maze_state&) = delete;
        maze_state& operator=(const maze_state&) = delete;

        [[nodiscard]] maze_state* left() const noexcept { return m_left.get(); }
        [[nodiscard]] maze_state* right() const noexcept { return m_right.get(); }
        [[nodiscard]] maze_state* parent() const noexcept { return m_parent; }

        [[nodiscard]] double epoch() const noexcept { return m_epoch; }
        [[nodiscard]] base64_view b64() const noexcept { return m_b64; }
        [[nodiscard]] std::span<const std::size_t> action_ids() const noexcept { return m_action_ids; }
        [[nodiscard]] state_key key() const noexcept { return {m_b64, m_epoch}; }
        [[nodiscard]] std::size_t depth() const noexcept;

        void set_action_ids(std::span<const std::size_t> ids) { m_action_ids.assign(ids.begin(), ids.end()); }

        void print(std::ostream& os) const;

    private:
        friend class maze_state_tree;

        double m_epoch{0.0};
        base64_str m_b64{"?"};
        std::vector<std::size_t> m_action_ids{};
        std::unique_ptr<maze_state> m_left{}, m_right{};
        // Non-owning: the parent owns this node through m_left or m_right
        maze_state* m_parent{nullptr};
    };

    /// @brief Unbalanced BST (CLRS) of maze states with java.util.TreeMap-style navigation
    /// @details All algorithms are iterative so degenerate (list-like) trees cannot overflow the stack.
    class maze_state_tree
    {
    public:
        enum class put_result : std::uint8_t { inserted, replaced, rejected };

        maze_state_tree() = default;
        ~maze_state_tree() { clear(); }
        maze_state_tree(const maze_state_tree&) = delete;
        maze_state_tree& operator=(const maze_state_tree&) = delete;
        maze_state_tree(maze_state_tree&&) noexcept = default;
        maze_state_tree& operator=(maze_state_tree&&) noexcept = default;

        [[nodiscard]] bool empty() const noexcept { return !m_root; }
        [[nodiscard]] std::size_t size() const noexcept { return m_count; }
        [[nodiscard]] std::size_t height() const;
        /// @brief Incremented on every structural or payload mutation
        [[nodiscard]] std::uint64_t revision() const noexcept { return m_revision; }
        [[nodiscard]] const maze_state* root() const noexcept { return m_root.get(); }

        /// @brief Deletes all nodes bottom-up; returns the number of nodes deleted
        std::size_t clear() noexcept;

        /// @brief Insert, or replace the action ids of an existing key (TreeMap::put semantics)
        put_result put(base64_view b64, double epoch, std::span<const std::size_t> action_ids = {});
        /// @brief Replace action ids only if the key exists
        bool update(const state_key& key, std::span<const std::size_t> action_ids);
        /// @brief Remove the key; returns the detached node (nullptr if not found)
        std::unique_ptr<maze_state> extract(const state_key& key);
        bool erase(const state_key& key) { return extract(key) != nullptr; }

        [[nodiscard]] const maze_state* search(const state_key& key) const noexcept;
        [[nodiscard]] const maze_state* minimum() const noexcept { return minimum(m_root.get()); }
        [[nodiscard]] const maze_state* maximum() const noexcept { return maximum(m_root.get()); }
        [[nodiscard]] static const maze_state* minimum(const maze_state* x) noexcept;
        [[nodiscard]] static const maze_state* maximum(const maze_state* x) noexcept;
        [[nodiscard]] static const maze_state* successor(const maze_state* x) noexcept;
        [[nodiscard]] static const maze_state* predecessor(const maze_state* x) noexcept;

        // java.util.TreeMap navigation: strictly less, <=, >=, strictly greater
        [[nodiscard]] const maze_state* lower(const state_key& key) const noexcept { return bound(key, false, false); }
        [[nodiscard]] const maze_state* floor(const state_key& key) const noexcept { return bound(key, false, true); }
        [[nodiscard]] const maze_state* ceiling(const state_key& key) const noexcept { return bound(key, true, true); }
        [[nodiscard]] const maze_state* higher(const state_key& key) const noexcept { return bound(key, true, false); }

        /// @brief Iterative traversal; fn(const maze_state&, std::size_t depth) may return false to stop early
        template <class Fn>
            requires std::invocable<Fn&, const maze_state&, std::size_t>
        void walk(const traversal order, Fn&& fn) const
        {
            struct frame
            {
                const maze_state* node;
                std::size_t depth;
                bool visit;
            };
            std::vector<frame> stack{};
            if (m_root) stack.push_back({m_root.get(), 0, false});
            while (!stack.empty())
            {
                const frame top = stack.back();
                stack.pop_back();
                if (top.visit)
                {
                    if constexpr (std::same_as<std::invoke_result_t<Fn&, const maze_state&, std::size_t>, bool>)
                    {
                        if (!fn(*top.node, top.depth)) return;
                    }
                    else
                    {
                        fn(*top.node, top.depth);
                    }
                    continue;
                }
                // Frames are pushed in reverse of the desired visiting order
                const auto push_children_and_self = [&stack, &top](const bool self_first, const bool self_middle)
                {
                    const auto* node = top.node;
                    if (!self_first && !self_middle) stack.push_back({node, top.depth, true});
                    if (node->right()) stack.push_back({node->right(), top.depth + 1, false});
                    if (self_middle) stack.push_back({node, top.depth, true});
                    if (node->left()) stack.push_back({node->left(), top.depth + 1, false});
                    if (self_first) stack.push_back({node, top.depth, true});
                };
                switch (order)
                {
                case traversal::pre_order: push_children_and_self(true, false); break;
                case traversal::in_order: push_children_and_self(false, true); break;
                case traversal::post_order: push_children_and_self(false, false); break;
                }
            }
        }

        /// @brief Serialize in pre-order (re-inserting in that order rebuilds the same shape)
        [[nodiscard]] std::string to_json(int indent = -1) const;
        /// @brief Parse a JSON array produced by to_json and put each state (TreeMap::putAll)
        /// @return Number of states read, or -1 if the document is invalid (tree is left unchanged)
        int from_json(const std::string& json);

    private:
        [[nodiscard]] const maze_state* bound(const state_key& key, bool greater, bool inclusive) const noexcept;
        std::unique_ptr<maze_state>& slot_of(const maze_state* node) noexcept;
        std::unique_ptr<maze_state> transplant(const maze_state* u, std::unique_ptr<maze_state> v) noexcept;

        std::unique_ptr<maze_state> m_root{};
        std::size_t m_count{0};
        std::uint64_t m_revision{0};
    };
} // namespace mazes::lua
