#include <MazeBuilder/io_utils.h>
#include <MazeBuilder/output_formats.h>

#include <filesystem>
#include <fstream>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC

// Third-party single-header library; keep its warnings out of our build output
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb/stb_image_write.h>
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif


namespace mazes
{
    namespace
    {
        struct image_buffer
        {
            std::string data;
            bool failed{false};
        };

        void append_image_data(void* context, void* data, int size) noexcept
        {
            auto& buffer = *static_cast<image_buffer*>(context);
            if (!buffer.failed)
            {
                try
                {
                    buffer.data.append(static_cast<const char*>(data), static_cast<std::size_t>(size));
                }
                catch (const std::exception&)
                {
                    buffer.failed = true;
                }
            }
        }
    }

    // delimiter = "\n"
    bool io_utils::write(std::ostream& oss, const std::string_view data, const std::string_view delimiter) noexcept
    {
        oss << data << delimiter;

        return oss.good();
    }

    bool io_utils::write_file(const std::string_view filename, const std::string_view data) noexcept
    {
        if (filename.empty())
        {
            return false;
        }

        std::filesystem::path data_path{filename};

        // Resolve relative paths against the current working directory instead of rejecting them.
        if (!data_path.is_absolute())
        {
            try
            {
                data_path = std::filesystem::absolute(data_path);
            }
            catch (const std::exception&)
            {
                return false;
            }
        }

        std::ofstream out_writer{data_path};

        if (!out_writer.is_open())
        {
            return false;
        }

        out_writer << data;

        out_writer.close();

        return out_writer.good();
    }

    bool io_utils::is_valid_path(const std::string_view path) noexcept
    {
        try
        {
            std::filesystem::path p{path};
            return !p.empty();
        }
        catch (const std::exception&)
        {
            return false;
        }
    }

    bool io_utils::is_an_absolute_path(const std::string_view path) noexcept
    {
        std::filesystem::path p(path);

        return p.is_absolute();
    }

    std::string io_utils::parent_path(const std::string_view filepath) noexcept
    {
        const std::filesystem::path p(filepath);

        return p.parent_path().string();
    }

    std::vector<std::uint8_t> io_utils::read_file_to_bytes(const std::filesystem::path& file_path) noexcept
    {
        std::ifstream file(file_path, std::ios::binary | std::ios::ate);
        if (!file.is_open())
        {
            return {};
        }

        const std::streamsize size = file.tellg();
        file.seekg(0, std::ios::beg);

        std::vector<std::uint8_t> buffer(static_cast<std::size_t>(size));
        if (size > 0 && !file.read(reinterpret_cast<char*>(buffer.data()), size))
        {
            return {};
        }

        return buffer;
    }

    bool io_utils::encode_image(const output_format format, const std::vector<std::uint8_t>& pixels,
                                const int width, const int height, std::string& output) noexcept
    {
        output.clear();
        if (width <= 0 || height <= 0 || pixels.size() / 4u < static_cast<std::size_t>(width) * static_cast<std::size_t>
            (height))
        {
            return false;
        }

        image_buffer buffer;
        int success = 0;
        switch (format)
        {
        case output_format::PNG:
            success = stbi_write_png_to_func(append_image_data, &buffer, width, height, 4, pixels.data(), width * 4);
            break;
        case output_format::JPG:
        case output_format::JPEG:
            success = stbi_write_jpg_to_func(append_image_data, &buffer, width, height, 4, pixels.data(), 95);
            break;
        case output_format::BMP:
            success = stbi_write_bmp_to_func(append_image_data, &buffer, width, height, 4, pixels.data());
            break;
        default:
            return false;
        }
        if (success == 0 || buffer.failed || buffer.data.empty())
        {
            return false;
        }
        output = std::move(buffer.data);
        return true;
    }

    bool io_utils::write_png(const std::filesystem::path& file_path, const std::vector<std::uint8_t>& pixels,
                             const int width,
                             const int height) noexcept
    {
        return stbi_write_png(file_path.string().c_str(), width, height, 4, pixels.data(), width * 4) != 0;
    }

    bool io_utils::write_jpg(const std::filesystem::path& file_path, const std::vector<std::uint8_t>& pixels,
                             const int width,
                             const int height, const int quality) noexcept
    {
        return stbi_write_jpg(file_path.string().c_str(), width, height, 4, pixels.data(), quality) != 0;
    }

    bool io_utils::write_bmp(const std::filesystem::path& file_path, const std::vector<std::uint8_t>& pixels,
                             const int width,
                             const int height) noexcept
    {
        return stbi_write_bmp(file_path.string().c_str(), width, height, 4, pixels.data()) != 0;
    }
} // namespace mazes
