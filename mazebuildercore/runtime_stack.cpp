#include <MazeBuilder/runtime_stack.h>

#include <MazeBuilder/async_logger.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/runtime_app.h>

#include <fmt/format.h>

#include <exception>
#include <functional>
#include <ranges>

namespace
{
    void rotate(std::vector<std::unique_ptr<mazes::state>>& states) noexcept
    {
        if (!states.empty())
        {
            std::ranges::rotate(states, states.begin() + 1);
        }
    }
}

// Fully qualify runtime_stack to avoid ambiguity
mazes::runtime_stack::runtime_stack(const mazes::runtime_app::context& ctx)
    : runtime_context(ctx)
{
}

void mazes::runtime_stack::push_state(state::ID state_id) noexcept
{
    m_pending.emplace_back(Operation::PUSH, state_id);
}

void mazes::runtime_stack::pop_state() noexcept
{
    m_pending.emplace_back(Operation::POP);
}

void mazes::runtime_stack::clear_states() noexcept
{
    m_pending.emplace_back(Operation::CLEAR);
}

void mazes::runtime_stack::rotate() noexcept
{
    m_pending.emplace_back(Operation::ROTATE);
}

void mazes::runtime_stack::apply_pending_changes() noexcept
{
    for (const auto& change : m_pending)
    {
        switch (change.action)
        {
        case Operation::PUSH:
            try
            {
                m_states.push_back(create_state(change.state_id));
            }
            catch (const std::exception& e)
            {
                async_logger::instance()->log(fmt::format("Failed to push state: {}\n", e.what()));
            }
            break;

        case Operation::POP:
            if (!m_states.empty())
            {
                m_states.pop_back();
            }
            break;

        case Operation::CLEAR:
            m_states.clear();
            break;
        case Operation::ROTATE:
            ::rotate(m_states);
            break;
        }
    }

    m_pending.clear();
}

bool mazes::runtime_stack::is_empty() const noexcept
{
    return m_states.empty() && m_pending.empty();
}

std::size_t mazes::runtime_stack::count() const noexcept
{
    return m_states.size();
}

void mazes::runtime_stack::visit_states(randomizer& rng, double elapsed) noexcept
{
    apply_pending_changes();

    while (!m_states.empty())
    {
        auto* top_state = m_states.back().get();
        if (top_state == nullptr)
        {
            m_states.pop_back();
            continue;
        }

        const bool should_continue = top_state->update(std::ref(rng), elapsed);
        apply_pending_changes();

        if (!should_continue)
        {
            break;
        }
    }
}
