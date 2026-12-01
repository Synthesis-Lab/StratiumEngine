#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Stratium {

    struct EngineTimingConfig {
        float fixed_timestep = 1.0f / 60.0f;
        float max_frame_delta = 0.25f;
        std::uint32_t max_fixed_steps_per_frame = 8;
    };

    struct EngineTiming {
        float frame_delta_seconds = 0.0f;
        float fixed_timestep = 0.0f;
        std::uint32_t fixed_steps = 0;
        float interpolation_alpha = 0.0f;
        float dropped_seconds = 0.0f;
    };

    class FixedStepClock {
    public:
        bool Configure(const EngineTimingConfig& config) noexcept
        {
            if (!std::isfinite(config.fixed_timestep) || config.fixed_timestep <= 0.0f ||
                !std::isfinite(config.max_frame_delta) ||
                config.max_frame_delta < config.fixed_timestep ||
                config.max_fixed_steps_per_frame == 0) {
                return false;
            }

            m_config = config;
            Reset();
            return true;
        }

        bool Advance(float elapsed_seconds, EngineTiming& timing) noexcept
        {
            if (!std::isfinite(elapsed_seconds) || elapsed_seconds < 0.0f) {
                return false;
            }

            const double fixed_timestep = static_cast<double>(m_config.fixed_timestep);
            const double clamped_delta = std::min(
                static_cast<double>(elapsed_seconds),
                static_cast<double>(m_config.max_frame_delta));
            const double max_accumulator =
                fixed_timestep * static_cast<double>(m_config.max_fixed_steps_per_frame);

            m_accumulator += clamped_delta;
            double dropped_seconds = static_cast<double>(elapsed_seconds) - clamped_delta;
            if (m_accumulator > max_accumulator) {
                dropped_seconds += m_accumulator - max_accumulator;
                m_accumulator = max_accumulator;
            }

            auto fixed_steps = static_cast<std::uint32_t>(m_accumulator / fixed_timestep);
            fixed_steps = std::min(fixed_steps, m_config.max_fixed_steps_per_frame);
            m_accumulator -= static_cast<double>(fixed_steps) * fixed_timestep;
            if (m_accumulator < 0.0) {
                m_accumulator = 0.0;
            }

            timing.frame_delta_seconds = static_cast<float>(clamped_delta);
            timing.fixed_timestep = m_config.fixed_timestep;
            timing.fixed_steps = fixed_steps;
            timing.interpolation_alpha = static_cast<float>(m_accumulator / fixed_timestep);
            timing.dropped_seconds = static_cast<float>(dropped_seconds);
            return true;
        }

        void Reset() noexcept
        {
            m_accumulator = 0.0;
        }

        const EngineTimingConfig& GetConfig() const noexcept
        {
            return m_config;
        }

    private:
        EngineTimingConfig m_config;
        double m_accumulator = 0.0;
    };

} // namespace Stratium
