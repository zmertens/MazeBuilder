// C-style interface for the MazeBuilder shared library (loaded from Lua via LuaJIT FFI)

#pragma once
#ifdef _WIN32
#define MAZE_API __declspec(dllexport)
#else
#define MAZE_API __attribute__((visibility("default")))
#endif

/// @file maze_builder_wrapper.h
/// @brief C-style interface for MazeBuilder maze state trees

#include <stddef.h>
#ifndef __cplusplus
#include <stdbool.h>
#endif

#ifdef __cplusplus
#define MAZE_NOEXCEPT noexcept
#else
#define MAZE_NOEXCEPT
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    /*
     * Maze state tree: a TreeMap-style binary search tree of maze states.
     *
     * Keys are (b64, epoch): ordered by base64 alphabet index (A-Z < a-z < 0-9 < + < /),
     * then by epoch. URL-safe '-' and '_' compare equal to '+' and '/'.
     *
     * Memory model (designed for LuaJIT FFI):
     *  - The only owned resource is the tree handle: pair mb_tree_new with ffi.gc(handle, mb_tree_free).
     *  - All other outputs are written into caller-allocated memory (ffi.new) or returned as
     *    mb_state_view, whose pointers BORROW from the tree and are valid only until the next
     *    mutating call (put/update/remove/poll/clear/from_json/free). Copy them immediately.
     */

    /// @brief Opaque tree handle
    typedef struct mb_state_tree mb_state_tree;

    /// @brief Read-only, borrowed view of one maze state (tree node)
    typedef struct mb_state_view
    {
        double epoch;
        const char *b64;           ///< NUL-terminated, b64_len bytes
        size_t b64_len;
        const size_t *action_ids;  ///< Game-defined enum values, e.g. transition effects
        size_t action_count;
        size_t depth;              ///< Distance from the root (0 for polled states)
    } mb_state_view;

    typedef enum mb_traversal
    {
        MB_IN_ORDER = 0,
        MB_PRE_ORDER = 1,
        MB_POST_ORDER = 2
    } mb_traversal;

    MAZE_API mb_state_tree *mb_tree_new(void) MAZE_NOEXCEPT;
    /// @brief Deletes every node bottom-up and the tree itself; NULL is ignored
    MAZE_API void mb_tree_free(mb_state_tree *tree) MAZE_NOEXCEPT;
    MAZE_API size_t mb_tree_size(const mb_state_tree *tree) MAZE_NOEXCEPT;
    MAZE_API size_t mb_tree_height(const mb_state_tree *tree) MAZE_NOEXCEPT;
    /// @return Number of nodes deleted
    MAZE_API size_t mb_tree_clear(mb_state_tree *tree) MAZE_NOEXCEPT;

    /// @brief Insert a state, or replace the action ids of an equal key (TreeMap.put)
    /// @return 1 inserted, 0 replaced, -1 rejected (NULL, invalid base64, or non-finite epoch)
    MAZE_API int mb_tree_put(mb_state_tree *tree, const char *b64, double epoch,
                             const size_t *action_ids, size_t action_count) MAZE_NOEXCEPT;
    /// @brief Generate a maze from CLI-style args (e.g. "--rows=8 --columns=8 --seed=3") and put its
    ///        base64 encoding; "--base64" output is stored as-is, plain text output is encoded
    /// @param out Optional; receives a view of the stored state on success
    /// @return Same as mb_tree_put
    MAZE_API int mb_tree_put_maze(mb_state_tree *tree, const char *args, double epoch,
                                  const size_t *action_ids, size_t action_count,
                                  mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief Replace action ids only if the key exists
    MAZE_API bool mb_tree_update(mb_state_tree *tree, const char *b64, double epoch,
                                 const size_t *action_ids, size_t action_count) MAZE_NOEXCEPT;
    MAZE_API bool mb_tree_remove(mb_state_tree *tree, const char *b64, double epoch) MAZE_NOEXCEPT;

    /// @brief Exact search; out may be NULL to test containment
    MAZE_API bool mb_tree_get(const mb_state_tree *tree, const char *b64, double epoch,
                              mb_state_view *out) MAZE_NOEXCEPT;
    MAZE_API bool mb_tree_first(const mb_state_tree *tree, mb_state_view *out) MAZE_NOEXCEPT;
    MAZE_API bool mb_tree_last(const mb_state_tree *tree, mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief Greatest key strictly less than the given key
    MAZE_API bool mb_tree_lower(const mb_state_tree *tree, const char *b64, double epoch,
                                mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief Greatest key less than or equal to the given key
    MAZE_API bool mb_tree_floor(const mb_state_tree *tree, const char *b64, double epoch,
                                mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief Least key greater than or equal to the given key
    MAZE_API bool mb_tree_ceiling(const mb_state_tree *tree, const char *b64, double epoch,
                                  mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief Least key strictly greater than the given key
    MAZE_API bool mb_tree_higher(const mb_state_tree *tree, const char *b64, double epoch,
                                 mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief In-order successor of an existing key (false if the key is absent or is the maximum)
    MAZE_API bool mb_tree_successor(const mb_state_tree *tree, const char *b64, double epoch,
                                    mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief In-order predecessor of an existing key (false if the key is absent or is the minimum)
    MAZE_API bool mb_tree_predecessor(const mb_state_tree *tree, const char *b64, double epoch,
                                      mb_state_view *out) MAZE_NOEXCEPT;
    /// @brief Remove and return the first/last state; the view stays valid until the next mutation
    MAZE_API bool mb_tree_poll_first(mb_state_tree *tree, mb_state_view *out) MAZE_NOEXCEPT;
    MAZE_API bool mb_tree_poll_last(mb_state_tree *tree, mb_state_view *out) MAZE_NOEXCEPT;

    /// @brief Fill out[0..capacity) with states in the given order (depth is set per node)
    /// @return Tree size; pass out=NULL to query the required capacity
    MAZE_API size_t mb_tree_walk(const mb_state_tree *tree, mb_traversal order,
                                 mb_state_view *out, size_t capacity) MAZE_NOEXCEPT;
    /// @brief In-order states between two keys (TreeMap.subMap)
    /// @return Number of matching states; at most capacity are written to out (out may be NULL)
    MAZE_API size_t mb_tree_range(const mb_state_tree *tree,
                                  const char *from_b64, double from_epoch, bool from_inclusive,
                                  const char *to_b64, double to_epoch, bool to_inclusive,
                                  mb_state_view *out, size_t capacity) MAZE_NOEXCEPT;

    /// @brief Serialize to a JSON array (pre-order) of {"b64","epoch","actions","depth"}
    /// @details Written with a NUL terminator only if capacity > return value (snprintf-style).
    /// @param indent Spaces for pretty printing, or -1 for compact output
    /// @return Length of the JSON text excluding the NUL terminator
    MAZE_API size_t mb_tree_to_json(mb_state_tree *tree, int indent, char *buffer,
                                    size_t capacity) MAZE_NOEXCEPT;
    /// @brief Put every state from JSON produced by mb_tree_to_json (TreeMap.putAll)
    /// @return Number of states read, or -1 on invalid input (tree left unchanged)
    MAZE_API int mb_tree_from_json(mb_state_tree *tree, const char *json) MAZE_NOEXCEPT;

    MAZE_API bool mb_state_is_base64(const char *b64) MAZE_NOEXCEPT;
    /// @brief Compare two keys with the tree ordering; returns -1, 0, or 1
    MAZE_API int mb_state_compare(const char *a_b64, double a_epoch,
                                  const char *b_b64, double b_epoch) MAZE_NOEXCEPT;
    /// @brief Decode a base64 state back to maze text (snprintf-style buffer contract)
    /// @return Decoded length excluding the NUL terminator, or 0 if b64 is invalid
    MAZE_API size_t mb_state_decode(const char *b64, char *buffer, size_t capacity) MAZE_NOEXCEPT;

#ifdef __cplusplus
}
#endif
