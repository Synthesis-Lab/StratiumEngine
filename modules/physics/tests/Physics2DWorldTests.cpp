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

    void TestRayCastAndContactEvents()
    {
        Stratium::Physics::Physics2DWorld world;
        Stratium::Physics::Physics2DConfig config;
        config.gravity = {0.0f, 0.0f};
        Check(world.Initialize(config), "query physics world should initialize");

        Stratium::Physics::Body2DSettings static_settings;
        static_settings.position = {0.0f, 0.0f};
        const auto static_body = world.CreateBody(static_settings);
        Check(static_cast<bool>(static_body), "static query body should be created");

        Stratium::Physics::Body2DSettings dynamic_settings;
        dynamic_settings.shape = Stratium::Physics::Shape2DType::Circle;
        dynamic_settings.motion = Stratium::Physics::Body2DMotion::Dynamic;
        dynamic_settings.position = {0.25f, 0.0f};
        const auto dynamic_body = world.CreateBody(dynamic_settings);
        Check(static_cast<bool>(dynamic_body), "dynamic query body should be created");

        const auto ray_hit = world.RayCast({-3.0f, 0.0f}, {1.0f, 0.0f}, 10.0f);
        Check(ray_hit.has_value() && ray_hit->body.index == static_body.index &&
                  ray_hit->body.generation == static_body.generation,
            "2D ray query should return the nearest body's generation-safe handle");
        Check(std::abs(ray_hit->distance - 2.5f) < 0.01f,
            "2D ray query should report hit distance");
        Check(!world.RayCast({0.0f, 0.0f}, {0.0f, 0.0f}, 5.0f) &&
                  !world.GetLastError().empty(),
            "invalid 2D rays should fail with an explicit error");

        Check(world.Step(1.0f / 60.0f),
            "2D physics should generate contact events after a simulation step");
        auto events = world.ConsumeContactEvents();
        Check(!events.overflowed, "normal 2D contacts should not overflow the event queue");
        bool began_contact = false;
        for (const auto& event : events.events) {
            began_contact |=
                event.type == Stratium::Physics::Contact2DEventType::Begin &&
                ((event.first.index == static_body.index &&
                  event.second.index == dynamic_body.index) ||
                 (event.first.index == dynamic_body.index &&
                  event.second.index == static_body.index));
        }
        Check(began_contact, "2D contact begin events should identify both bodies");

        Check(world.SetTransform(dynamic_body, {10.0f, 0.0f}, 0.0f),
            "dynamic body should move for contact-end test");
        Check(world.Step(1.0f / 60.0f),
            "2D physics should step after moving a body");
        events = world.ConsumeContactEvents();
        bool ended_contact = false;
        for (const auto& event : events.events) {
            ended_contact |=
                event.type == Stratium::Physics::Contact2DEventType::End &&
                ((event.first.index == static_body.index &&
                  event.second.index == dynamic_body.index) ||
                 (event.first.index == dynamic_body.index &&
                  event.second.index == static_body.index));
        }
        Check(ended_contact, "2D contact end events should be queued");
    }

} // namespace

int main()
{
    TestDynamicBodyAndHandleLifetime();
    TestInvalidInput();
    TestRayCastAndContactEvents();
    std::cout << "2D physics tests passed.\n";
    return EXIT_SUCCESS;
}
