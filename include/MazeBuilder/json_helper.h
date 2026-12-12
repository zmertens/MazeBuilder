#ifndef JSON_HELPER_H
#define JSON_HELPER_H

#include <string>
#include <memory>
#include <unordered_map>
#include <vector>

/// @file json_helper.h
/// @namespace mazes
namespace mazes
{
    /// @class json_helper
    /// @brief JSON helper class
    /// @details This class provides methods to convert a map of strings into a JSON string
    class json_helper
    {
    public:
        /// @brief Default constructor
        explicit json_helper();

        /// @brief Destructor
        ~json_helper();

        // Copy constructor
        json_helper(const json_helper& other);

        // Copy assignment operator
        json_helper& operator=(const json_helper& other);

        // Move constructor
        json_helper(json_helper&& other) noexcept = default;

        // Move assignment operator
        json_helper& operator=(json_helper&& other) noexcept = default;

        /// @brief Get the contents of a map as a string in JSON format
        /// @param map
        /// @param pretty_print Number of spaces to use for indenting the JSON string
        /// @return JSON string representation of the map
        static std::string dump_s(const std::unordered_map<std::string, std::string>& map,
                                int pretty_print = 4) noexcept;

        /// @brief Get the contents of a vector of maps as a JSON string
        /// @param vec
        /// @param pretty_print Number of spaces to use for indenting the JSON string
        /// @return JSON string representation of the vector of maps
        static std::string dump_s(const std::vector<std::unordered_map<std::string, std::string>>& vec,
                                int pretty_print = 4) noexcept;

        /// @brief Parse and set a JSON string into a C++ map
        /// @param s
        /// @param m
        /// @return success or failure on parse
        static bool from(const std::string& s, std::unordered_map<std::string, std::string>& m) noexcept;

        /// @brief Parse a JSON file into a C++ map from a file on disk
        /// @param filename
        /// @param m
        /// @return
        static bool load(const std::string& filename, std::unordered_map<std::string, std::string>& m) noexcept;

        /// @brief Parse a JSON array string into a vector of maps
        /// @param s JSON string containing an array of objects
        /// @param vm Vector of maps to populate with parsed objects
        /// @return success or failure on parse
        static bool from_array(const std::string& s,
                               std::vector<std::unordered_map<std::string, std::string>>& vm) noexcept;

        /// @brief Load a JSON array file into a vector of maps
        /// @param filename Path to JSON file containing an array of objects
        /// @param vm Vector of maps to populate with parsed objects
        /// @return success or failure on load/parse
        static bool load_array(const std::string& filename,
                               std::vector<std::unordered_map<std::string, std::string>>& vm) noexcept;

    private:
        /// @brief Forward declaration of the implementation class
        class json_helper_impl;
        std::unique_ptr<json_helper_impl> impl;
    };
} // namespace mazes

#endif // JSON_HELPER_H
