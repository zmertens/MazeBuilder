#ifndef WRITE_TO_OUTPUT_STATE_H
#define WRITE_TO_OUTPUT_STATE_H

#include <MazeBuilder/resource_identifiers.h>
#include <MazeBuilder/runtime_app.h>
#include <MazeBuilder/state.h>

#include <string>
#include <string_view>

/// @namespace mazes
/// @file write_to_output_state.h
namespace mazes
{
    class args;
    class configurator;
    class randomizer;
    class runtime_stack;

    /// @brief Base state for creating output from mazes (pixels, stringify, OBJ)
    /// This state encapsulates the common setup, creation, and output-writing logic
    /// for states that generate maze output in various formats.
    /// The output argument is either a file path (the extension selects the format) or a bare
    /// keyword that prints to stdout: "stdout" or "text" (plain string), or "obj" (Wavefront OBJ).
    /// With Base64, bare image format keywords also select stdout.
    class write_to_output_state : public state
    {
    public:
        /// @brief Construct a new write to output state
        /// @param ctx The runtime context
        /// @param stack The runtime stack to allow pushing/popping states
        explicit write_to_output_state(const runtime_app::context& ctx, runtime_stack* stack);

        ~write_to_output_state() override;

        /// @brief Update the state with the given arguments and delta time
        /// Common logic for parsing arguments, creating output, and writing to file
        /// @param rng The randomizer for the algorithm
        /// @param delta_time Time elapsed since the last update
        /// @return False to indicate the state has completed (pops itself from the stack)
        bool update(randomizer& rng, double delta_time) noexcept override final;

        void draw() const noexcept override;

    protected:
        /// @brief Builds the configuration for create(), sizing it to the current grid
        /// @details Also selects current_grid_id from the distances argument
        [[nodiscard]] configurator make_config(const args& a) noexcept;

        /// @brief Write the output to the target destination
        /// Subclasses should override this to handle format-specific writing
        /// @param output_target The target file path; never called for stdout keywords
        /// @param output_content The content to write
        /// @return True if write was successful, false otherwise
        [[nodiscard]] virtual bool write_output(const std::string& output_target,
                                                const std::string& output_content) noexcept = 0;

        /// @brief Prepare original-format bytes using the output path or bare format keyword.
        [[nodiscard]] virtual bool prepare_base64_content(const std::string& output_target,
                                                          std::string& output_content) noexcept;

        args_manager* args_mapper;
        grid_manager* grid_mapper;
        processed_text_manager* processed_text_mapper;
        grid_identifier current_grid_id;
        std::string m_result;
    };
} // namespace mazes

#endif // WRITE_TO_OUTPUT_STATE_H
