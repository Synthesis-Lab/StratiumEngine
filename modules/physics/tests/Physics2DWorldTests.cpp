#include "StratiumEngine/Physics/Physics2DWorld.hpp"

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

    void TestDynamicBodyAndHandleLifetime()
    {
        Stratium::Physics::Physics2DWorld world;
        Stratium::Physics::Physics2DConfig config;
        config.gravity = {0.0f, -10.0f};
        Check(world.Initialize(config), "2D physics world should initialize");

        Stratium::Physics::Body2DSettings settings;
        settings.motion = Stratium::Physics::Body2DMotion::Dynamic;
        settings.position = {2.0f, 4.0f};
        const auto body = world.CreateBody(settings);
        Check(static_cast<bool>(body), "dynamic Box2D body should be created");

        for (int step = 0; step < 60; ++step) {
            Check(world.Step(1.0f / 60.0f), "2D physics should accept a fixed timestep");
        }
        const auto state = world.GetBodyState(body);
        Check(state.has_value(), "body state should be readable");
        Check(state->position.y < 4.0f, "gravity should move a dynamic body down");

        Check(world.SetLinearVelocity(body, {3.0f, 0.0f}), "body velocity should be set");
        Check(world.ApplyLinearImpulse(body, {1.0f, 0.0f}), "body should accept an impulse");
        Check(world.DestroyBody(body), "body should be destroyed");
        Check(!world.GetBodyState(body), "destroyed body handle should be invalid");

        const auto replacement = world.CreateBody(settings);
        Check(replacement.index == body.index, "released body slot should be reused");
        Check(replacement.generation != body.generation,
            "reused body slot should advance its generation");
        Check(!world.DestroyBody(body), "stale body handle should not destroy a replacement");

        world.Shutdown();
        Check(world.Initialize(config), "world should reinitialize after shutdown");
        const auto after_restart = world.CreateBody(settings);
        Check(after_restart.generation != replacement.generation,
            "body generation should remain unique across world restarts");
        Check(!world.GetBodyState(replacement),
            "body handles from before shutdown must remain invalid after restart");
    }

    void TestInvalidInput()
    {
        Stratium::Physics::Physics2DWorld world;
        Stratium::Physics::Physics2DConfig invalid_config;
        invalid_config.fixed_timestep = 0.0f;
        Check(!world.Initialize(invalid_config), "invalid configuration should be rejected");
        Check(!world.GetLastError().empty(), "configuration failure should report an error");
        invalid_config.fixed_timestep = std::numeric_limits<float>::max();
        Check(!world.Initialize(invalid_config),
            "overflowing accumulated timestep configuration should be rejected");

        Check(world.Initialize(), "world should initialize after rejected configuration");
        Check(!world.Step(-1.0f), "negative timestep should be rejected");
        Check(!world.Step(std::numeric_limits<float>::infinity()),
            "infinite timestep should be rejected");

        Stratium::Physics::Body2DSettings invalid_body;
        invalid_body.shape = Stratium::Physics::Shape2DType::Circle;
        invalid_body.radius = 0.0f;
        Check(!world.CreateBody(invalid_body), "invalid circle radius should be rejected");
        Check(!world.GetLastError().empty(), "body failure should report an error");

        invalid_body.radius = 1.0f;
        invalid_body.motion = static_cast<Stratium::Physics::Body2DMotion>(255);
        Check(!world.CreateBody(invalid_body), "unsupported body motion should be rejected");
    }

} // namespace

int main()
{
    TestDynamicBodyAndHandleLifetime();
    TestInvalidInput();
    std::cout << "2D physics tests passed.\n";
    return EXIT_SUCCESS;
}
