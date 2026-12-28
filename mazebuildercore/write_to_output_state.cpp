#include <MazeBuilder/write_to_output_state.h>

#include <MazeBuilder/args.h>
#include <MazeBuilder/async_logger.h>
#include <MazeBuilder/bytes.h>
#include <MazeBuilder/configurator.h>
#include <MazeBuilder/create_contract.h>
#include <MazeBuilder/grid_interface.h>
#include <MazeBuilder/grid_operations.h>
#include <MazeBuilder/io_utils.h>
#include <MazeBuilder/output_formats.h>
#include <MazeBuilder/processed_text.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/resource_identifiers.h>
#include <MazeBuilder/resource_management.h>
#include <MazeBuilder/runtime_stack.h>
#include <MazeBuilder/state_utils.h>

#include <fmt/format.h>

#include <filesystem>
#include <string>

namespace mazes
{
    write_to_output_state::write_to_output_state(const runtime_app::context& ctx, runtime_stack* stack)
        : state(ctx, stack),
          args_mapper{ctx.get_args_manager()},
          grid_mapper{ctx.get_grid_manager()},
          processed_text_mapper{ctx.get_text_manager()},
          current_grid_id{grid_identifier::BASIC}
    {
        state_utils::validate_mappers(args_mapper, grid_mapper, processed_text_mapper);
    }

    write_to_output_state::~write_to_output_state() = default;

    configurator write_to_output_state::make_config(const args& a) noexcept
    {
        auto cfg = state_utils::build_configurator(a);
        current_grid_id = cfg.distances() ? grid_identifier::DISTANCE : grid_identifier::BASIC;

        try
        {
            const auto [rows, cols, levels] = grid_mapper->get(current_grid_id).operations().get_dimensions();
            cfg.ensure_rows(rows).ensure_columns(cols).ensure_levels(levels);
        }
        catch (const std::exception& e)
        {
            async_logger::instance()->log(fmt::format("Could not read grid dimensions: {}\n", e.what()));
        }

        return cfg;
    }

    void write_to_output_state::draw() const noexcept
    {
        // Implementation of the draw function
    }

    bool write_to_output_state::prepare_base64_content([[maybe_unused]] const std::string& output_target,
                                                       [[maybe_unused]] std::string& output_content) noexcept
    {
        return true;
    }

    bool write_to_output_state::update(randomizer& rng, [[maybe_unused]] double delta_time) noexcept
    {
        const auto& parsed_args{args_mapper->get(args_identifier::PARSED)};
        const auto parsed_args_front = parsed_args.front();

        // Concrete states mix in create_contract alongside this base
        auto* creator = dynamic_cast<create_contract*>(this);
        if (!creator)
        {
            request_stack_pop();
            return false;
        }

        auto out = creator->create_as<std::string>(parsed_args, rng).value_or(std::string{});

        const bool base64 = parsed_args_front.contains(args::BASE64_WORD_STR);
        std::string output_target, format_target;
        if (const auto it = parsed_args_front.find(args::OUTPUT_ID_WORD_STR); it != parsed_args_front.cend())
        {
            format_target = it->second;
            const auto stdout_format = stdout_format_from_sv(it->second);
            const bool stdout_image = base64 && base64_stdout_image_format(it->second) != output_format::TOTAL;
            output_target = stdout_format != output_format::TOTAL || stdout_image ? "" : it->second;
        }
        bool content_ready = true;
        if (base64)
        {
            content_ready = prepare_base64_content(format_target, out);
            if (content_ready)
            {
                out = bytes::encode(out);
            }
            else
            {
                async_logger::instance()->log("Failed to prepare Base64 output for " + format_target);
                out.clear();
            }
        }

        // Image states produce no text content but still write their pixels to the target
        if (!output_target.empty() && content_ready)
        {
            auto destination = output_target;
            if (base64)
            {
                destination = std::filesystem::path(output_target).replace_extension(".base64").string();
            }
            if (base64 ? io_utils::write_file(destination, out) : write_output(destination, out))
            {
                if (!base64)
                {
                    out = "Successfully wrote maze to " + destination;
                }
            }
            else
            {
                async_logger::instance()->log("Failed to write maze to " + destination);
                out.clear();
            }
        }

        processed_text_mapper->get(processed_text_identifier::FINISHED).set(out);

        request_stack_pop();
        if (state_utils::advance_args(get_context()))
        {
            request_stack_push(ID::PARSE);
        }

        return true;
    }
} // namespace mazes
