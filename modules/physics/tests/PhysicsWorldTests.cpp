#include "StratiumEngine/Physics/PhysicsWorld.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestRayCastAndContactEvents()
    {
        Stratium::Physics::PhysicsWorld world;
        Stratium::Physics::PhysicsConfig config;
        config.gravity = {0.0f, 0.0f, 0.0f};
        config.worker_threads = 1;
        Check(world.Initialize(config), "3D physics world should initialize");

        Stratium::Physics::BodySettings static_settings;
        static_settings.shape = Stratium::Physics::ShapeType::Sphere;
        static_settings.position = {0.0f, 0.0f, 0.0f};
        const auto static_body = world.CreateBody(static_settings);
        Check(static_cast<bool>(static_body), "static 3D query body should be created");

        Stratium::Physics::BodySettings dynamic_settings = static_settings;
        dynamic_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
        dynamic_settings.position = {0.25f, 0.0f, 0.0f};
        const auto dynamic_body = world.CreateBody(dynamic_settings);
        Check(static_cast<bool>(dynamic_body), "dynamic 3D query body should be created");

        const auto ray_hit = world.RayCast(
            {-3.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, 10.0f);
        Check(ray_hit.has_value() && ray_hit->body.index == static_body.index &&
                  ray_hit->body.generation == static_body.generation,
            "3D ray query should return the nearest body's generation-safe handle");
        Check(std::abs(ray_hit->distance - 2.5f) < 0.01f,
            "3D ray query should report hit distance");
        Check(!world.RayCast(
                  {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 5.0f) &&
                  !world.GetLastError().empty(),
            "invalid 3D rays should fail with an explicit error");

        Check(world.Step(1.0f / 60.0f),
            "3D physics should generate contact events after a simulation step");
        auto events = world.ConsumeContactEvents();
        Check(!events.overflowed, "normal 3D contacts should not overflow the event queue");
        bool began_contact = false;
        for (const auto& event : events.events) {
            began_contact |=
                event.type == Stratium::Physics::ContactEventType::Begin &&
                ((event.first.index == static_body.index &&
                  event.second.index == dynamic_body.index) ||
                 (event.first.index == dynamic_body.index &&
                  event.second.index == static_body.index));
        }
        Check(began_contact, "3D contact begin events should identify both bodies");

        Check(world.SetPositionAndRotation(
                  dynamic_body, {10.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 0.0f}),
            "dynamic 3D body should move for contact-end test");
        Check(world.Step(1.0f / 60.0f),
            "3D physics should step after moving a body");
        events = world.ConsumeContactEvents();
        bool ended_contact = false;
        for (const auto& event : events.events) {
            ended_contact |=
                event.type == Stratium::Physics::ContactEventType::End &&
                ((event.first.index == static_body.index &&
                  event.second.index == dynamic_body.index) ||
                 (event.first.index == dynamic_body.index &&
                  event.second.index == static_body.index));
        }
        Check(ended_contact, "3D contact end events should be queued");
    }

} // namespace

int main()
{
    TestRayCastAndContactEvents();
    std::cout << "3D physics tests passed.\n";
    return EXIT_SUCCESS;
}
