#include <MazeBuilder/bytes.h>

#include <cpp-base64/base64.h>

#include <algorithm>
#include <ranges>

namespace mazes
{
    std::string bytes::encode(std::string_view sv) noexcept
    {
        return base64_encode(std::string{sv});
    }

    std::string bytes::decode(std::string_view sv) noexcept
    {
        return base64_decode(std::string{sv});
    }

    std::string_view bytes::bytes_to_string(const std::vector<std::uint8_t>& bytes) noexcept
    {
        if (bytes.empty())
        {
            return {};
        }

        // Construct string directly from bytes (binary-safe)
        return std::string_view{reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    std::vector<std::uint8_t> bytes::to_bytes(const std::string_view sv) noexcept
    {
        if (sv.empty())
        {
            return {};
        }

        return {
            reinterpret_cast<const std::uint8_t*>(sv.data()),
            reinterpret_cast<const std::uint8_t*>(sv.data()) + sv.size()
        };
    }

    std::string bytes::to_base36_str(std::uint32_t value) noexcept
    {
        static constexpr auto BASE36_CHAR_SET = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        std::string result;
        do
        {
            result.push_back(BASE36_CHAR_SET[value % 36]);

            value /= 36;
        }
        while (value > 0);

        std::ranges::reverse(result);

        return result;
    }

    std::uint32_t bytes::from_base36_str(const std::string_view sv) noexcept
    {
        std::uint32_t result{0};
        for (const char c : sv)
        {
            result *= 36;
            if (c >= '0' && c <= '9')
            {
                result += c - '0';
            }
            else if (c >= 'A' && c <= 'Z')
            {
                result += c - 'A' + 10;
            }
            else if (c >= 'a' && c <= 'z')
            {
                result += c - 'a' + 10;
            }
        }
        return result;
    }
} // namespace mazes
