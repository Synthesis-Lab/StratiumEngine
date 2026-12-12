#pragma once

#include "StratiumEngine/ECS/Registry.hpp"

#include <cstddef>
#include <deque>
#include <functional>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace Stratium::ECS {

    // Capture entity IDs or values, never references into component pools.
    class DeferredCommands {
    public:
        template<typename Function>
        void Enqueue(Function&& function)
        {
            using CommandFunction = std::decay_t<Function>;
            static_assert(
                std::is_invocable_r_v<void, CommandFunction&, Registry&>,
                "Deferred commands must be callable with Registry& and return void.");
            static_assert(
                std::is_copy_constructible_v<CommandFunction>,
                "Deferred commands must be copy constructible.");

            std::function<void(Registry&)> command{
                std::forward<Function>(function)};
            if (!command) {
                throw std::invalid_argument("Deferred command cannot be empty.");
            }
            m_commands.push_back(std::move(command));
        }

        std::size_t Flush(Registry& registry)
        {
            if (registry.IsIterating()) {
                throw std::logic_error(
                    "Deferred ECS commands cannot be flushed during iteration.");
            }
            if (m_flushing) {
                throw std::logic_error(
                    "Deferred ECS command flushing is not reentrant.");
            }

            struct FlushGuard {
                explicit FlushGuard(bool& flushing) : m_flushing(flushing)
                {
                    m_flushing = true;
                }

                ~FlushGuard()
                {
                    m_flushing = false;
                }

                bool& m_flushing;
            } guard{m_flushing};

            const auto batch_size = m_commands.size();
            std::size_t executed = 0;
            for (; executed < batch_size; ++executed) {
                auto command = std::move(m_commands.front());
                m_commands.pop_front();
                command(registry);
            }
            return executed;
        }

        std::size_t PendingCount() const noexcept
        {
            return m_commands.size();
        }

    private:
        std::deque<std::function<void(Registry&)>> m_commands;
        bool m_flushing = false;
    };

} // namespace Stratium::ECS
