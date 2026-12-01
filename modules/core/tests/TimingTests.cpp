#include "StratiumEngine/Core/FixedStepClock.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestFixedStepAccumulation()
    {
        Stratium::FixedStepClock clock;
        Stratium::EngineTiming timing;

        Check(clock.Advance(1.0f / 120.0f, timing),
            "clock should accept a finite non-negative frame delta");
        Check(timing.fixed_steps == 0, "partial fixed steps should remain in the accumulator");
        Check(std::abs(timing.interpolation_alpha - 0.5f) < 0.001f,
            "interpolation alpha should represent the accumulated fraction");

        Check(clock.Advance(1.0f / 120.0f, timing),
            "clock should accept the second partial frame");
        Check(timing.fixed_steps == 1, "two half-steps should produce one fixed step");
        Check(timing.interpolation_alpha < 0.001f,
            "completed fixed steps should leave no significant accumulator remainder");
    }

    void TestFrameAndStepClamping()
    {
        Stratium::FixedStepClock clock;
        Stratium::EngineTiming timing;

        Check(clock.Advance(0.5f, timing), "clock should accept a long finite frame");
        Check(timing.frame_delta_seconds == clock.GetConfig().max_frame_delta,
            "frame delta should be clamped to its configured maximum");
        Check(timing.fixed_steps == clock.GetConfig().max_fixed_steps_per_frame,
            "fixed updates should be capped per frame");
        Check(timing.dropped_seconds > 0.0f,
            "time excluded by frame and step caps should be reported as dropped");
        Check(timing.interpolation_alpha >= 0.0f && timing.interpolation_alpha < 1.0f,
            "interpolation alpha should remain within [0, 1)");
    }

    void TestInvalidInputAndConfiguration()
    {
        Stratium::FixedStepClock clock;
        Stratium::EngineTiming timing;

        Check(!clock.Advance(-0.1f, timing), "negative frame deltas should be rejected");
        Check(!clock.Advance(std::numeric_limits<float>::infinity(), timing),
            "infinite frame deltas should be rejected");
        Check(timing.fixed_steps == 0, "rejected frame deltas should not mutate output");

        const auto previous = clock.GetConfig();
        auto invalid = previous;
        invalid.max_frame_delta = invalid.fixed_timestep * 0.5f;
        Check(!clock.Configure(invalid), "maximum frame delta shorter than one step is invalid");
        Check(clock.GetConfig().max_frame_delta == previous.max_frame_delta,
            "rejected configuration should preserve the previous settings");
    }

} // namespace

int main()
{
    TestFixedStepAccumulation();
    TestFrameAndStepClamping();
    TestInvalidInputAndConfiguration();
    std::cout << "Timing tests passed.\n";
    return EXIT_SUCCESS;
}
