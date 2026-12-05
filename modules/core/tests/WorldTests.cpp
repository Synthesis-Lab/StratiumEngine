#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {

    struct Position {
        float x;
        float y;
    };

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestWorldEntityAndComponentLifecycle()
    {
        Stratium::World world;
        const auto entity = world.CreateEntity();
        auto& position = world.GetRegistry().Emplace<Position>(entity, Position{1.0f, 2.0f});

        Check(world.IsAlive(entity), "new world entity should be alive");
        Check(world.EntityCount() == 1, "world should report its live entity count");
        Check(world.GetRegistry().Has<Position>(entity), "world registry should store components");

        position.x = 3.0f;
        Check(world.GetRegistry().Get<Position>(entity).x == 3.0f,
            "world registry should expose mutable component data");
        Check(world.DestroyEntity(entity), "world should destroy a live entity");
        Check(!world.IsAlive(entity), "destroyed world entity should be stale");
        Check(world.EntityCount() == 0, "destroyed entities should not count as live");
        Check(!world.GetRegistry().Has<Position>(entity),
            "destroying an entity should remove its components");
    }

    void TestTransformHierarchy()
    {
        Stratium::World world;
        const auto parent = world.CreateEntity();
        const auto child = world.CreateEntity();
        world.AddTransform(parent).SetLocalPosition({10.0f, 0.0f, 0.0f});
        world.AddTransform(child).SetLocalPosition({2.0f, 0.0f, 0.0f});

        Check(world.SetParent(child, parent), "world should attach a child to a transform parent");
        Check(!world.SetParent(parent, child), "world should reject transform hierarchy cycles");
        Check(world.UpdateTransforms(), "valid transform hierarchy should update");
        Check(world.TryGetTransform(child)->GetWorldMatrix()[3].x == 12.0f,
            "child world position should include its parent's transform");

        world.TryGetTransform(parent)->SetLocalPosition({15.0f, 0.0f, 0.0f});
        Check(world.UpdateTransforms(), "dirty parent transforms should update");
        Check(world.TryGetTransform(child)->GetWorldMatrix()[3].x == 17.0f,
            "parent changes should invalidate child world transforms");

        Check(world.DestroyEntity(parent), "world should destroy transform parents");
        Check(world.TryGetTransform(child)->GetParent() == Stratium::ECS::Entity{},
            "destroying a parent should detach its direct children");
        Check(world.UpdateTransforms(), "detached child transforms should remain valid");
        Check(world.TryGetTransform(child)->GetWorldMatrix()[3].x == 2.0f,
            "detached children should retain their local transform");
    }

    void TestMeshRenderComponentLifecycle()
    {
        Stratium::World world;
        const auto entity = world.CreateEntity();
        world.AddTransform(entity);
        auto& mesh_render = world.GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
            entity,
            Stratium::Graphics::MeshRender{{7}, false});

        Check(mesh_render.mesh.index == 7, "mesh render should keep the non-owning mesh handle");
        Check(!mesh_render.visible, "mesh render visibility should be configurable");
        Check(world.GetRegistry().Has<Stratium::Graphics::MeshRender>(entity),
            "mesh render should be attachable as an ECS component");

        int drawable_count = 0;
        world.GetRegistry().Each<Stratium::Transform, Stratium::Graphics::MeshRender>(
            [&drawable_count](
                Stratium::ECS::Entity,
                Stratium::Transform&,
                Stratium::Graphics::MeshRender& render) {
                if (render.visible) {
                    ++drawable_count;
                }
            });
        Check(drawable_count == 0, "hidden mesh renders should not be drawable");

        mesh_render.visible = true;
        world.GetRegistry().Each<Stratium::Transform, Stratium::Graphics::MeshRender>(
            [&drawable_count](
                Stratium::ECS::Entity,
                Stratium::Transform&,
                Stratium::Graphics::MeshRender& render) {
                if (render.visible) {
                    ++drawable_count;
                }
            });
        Check(drawable_count == 1, "visible mesh render with a transform should be drawable");

        Check(world.DestroyEntity(entity), "destroying a render entity should succeed");
        Check(!world.GetRegistry().Has<Stratium::Graphics::MeshRender>(entity),
            "destroying a render entity should remove its render component");
    }

    void TestPhysicsTransformSynchronization()
    {
        Stratium::Physics::PhysicsWorld physics;
        Stratium::Physics::PhysicsConfig physics_config;
        physics_config.worker_threads = 1;
        Check(physics.Initialize(physics_config), "physics world should initialize for sync tests");

        Stratium::World world;
        Check(world.AttachPhysicsWorld(physics), "world should attach to initialized physics");

        const auto dynamic_entity = world.CreateEntity();
        world.AddTransform(dynamic_entity).SetLocalPosition({0.0f, 5.0f, 0.0f});
        Stratium::Physics::BodySettings dynamic_settings;
        dynamic_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
        auto* dynamic_body = world.AddRigidBody(dynamic_entity, dynamic_settings);
        Check(dynamic_body != nullptr, "world should create a dynamic body from its transform");
        const auto dynamic_handle = dynamic_body->GetHandle();

        bool destroy_rejected = false;
        world.GetRegistry().Each<Stratium::RigidBody>(
            [&world, dynamic_entity, &destroy_rejected](
                Stratium::ECS::Entity,
                Stratium::RigidBody&) {
                try {
                    world.DestroyEntity(dynamic_entity);
                } catch (const std::logic_error&) {
                    destroy_rejected = true;
                }
            });
        Check(destroy_rejected, "entity destruction during ECS iteration should be rejected");
        Check(physics.GetBodyState(dynamic_handle).has_value(),
            "rejected entity destruction must preserve its physics body");

        Check(world.StepPhysics(1.0f / 60.0f), "world should step and synchronize physics");
        const auto dynamic_state = physics.GetBodyState(dynamic_handle);
        Check(dynamic_state.has_value(), "dynamic rigid body should remain valid after stepping");
        Check(dynamic_state->position.y < 5.0f,
            "dynamic body should move under gravity");
        Check(std::abs(world.TryGetTransform(dynamic_entity)->GetLocalPosition().y -
                       dynamic_state->position.y) < 0.0001f,
            "dynamic body state should be copied back into its Transform");

        const auto static_entity = world.CreateEntity();
        world.AddTransform(static_entity).SetLocalPosition({2.0f, 3.0f, 0.0f});
        Stratium::Physics::BodySettings static_settings;
        static_settings.motion = Stratium::Physics::BodyMotion::Static;
        auto* static_body = world.AddRigidBody(static_entity, static_settings);
        Check(static_body != nullptr, "world should create a static body");
        const auto static_handle = static_body->GetHandle();
        Check(!world.SetParent(dynamic_entity, static_entity),
            "rigid-body entities should remain roots in the transform hierarchy");
        world.TryGetTransform(static_entity)->SetLocalPosition({6.0f, 3.0f, 0.0f});
        Check(world.StepPhysics(0.0f), "zero-delta sync should propagate static transforms");
        const auto static_state = physics.GetBodyState(static_handle);
        Check(static_state.has_value() && static_state->position.x == 6.0f,
            "static body position should follow the authored Transform");

        const auto kinematic_entity = world.CreateEntity();
        world.AddTransform(kinematic_entity).SetLocalPosition({1.0f, 2.0f, 0.0f});
        auto kinematic_settings = static_settings;
        kinematic_settings.motion = Stratium::Physics::BodyMotion::Kinematic;
        auto* kinematic_body = world.AddRigidBody(kinematic_entity, kinematic_settings);
        Check(kinematic_body != nullptr, "world should create a kinematic body");
        const auto kinematic_handle = kinematic_body->GetHandle();
        world.TryGetTransform(kinematic_entity)->SetLocalPosition({4.0f, 2.0f, 0.0f});
        Check(world.StepPhysics(0.0f), "kinematic Transform should synchronize before physics");
        const auto kinematic_state = physics.GetBodyState(kinematic_handle);
        Check(kinematic_state.has_value() && kinematic_state->position.x == 4.0f,
            "kinematic body position should follow the authored Transform");

        Check(world.RemoveRigidBody(static_entity), "World should remove rigid bodies explicitly");
        Check(!physics.GetBodyState(static_handle).has_value(),
            "removing a RigidBody should release its physics body");
        Check(world.DestroyEntity(dynamic_entity), "destroying a dynamic entity should succeed");
        Check(!physics.GetBodyState(dynamic_handle).has_value(),
            "destroying an entity should release its physics body");

        const auto persistent_entity = world.CreateEntity();
        world.AddTransform(persistent_entity).SetLocalPosition({1.0f, 2.0f, 3.0f});
        auto* persistent_body = world.AddRigidBody(persistent_entity, static_settings);
        Check(persistent_body != nullptr, "world should create a persistent body");
        const auto old_handle = persistent_body->GetHandle();
        Check(world.DetachPhysicsWorld(), "world should detach all physics bodies");
        Check(!physics.GetBodyState(old_handle).has_value(),
            "detaching physics should release existing bodies");
        Check(world.AttachPhysicsWorld(physics), "world should recreate bodies on reattachment");
        const auto new_handle = world.GetRegistry().Get<Stratium::RigidBody>(
            persistent_entity).GetHandle();
        Check(new_handle && physics.GetBodyState(new_handle).has_value(),
            "reattachment should recreate body handles from component settings");
        Check(!physics.GetBodyState(old_handle).has_value(),
            "reattached bodies should not reuse the previous valid generation");

        Check(world.DetachPhysicsWorld(), "world should release physics bodies before shutdown");
        physics.Shutdown();
    }

    void TestPhysics2DTransformSynchronization()
    {
        Stratium::Physics::PhysicsWorld physics_3d;
        Stratium::Physics::PhysicsConfig physics_3d_config;
        physics_3d_config.worker_threads = 1;
        Check(physics_3d.Initialize(physics_3d_config),
            "3D physics world should initialize for World sync tests");

        Stratium::Physics::Physics2DWorld physics_2d;
        Stratium::Physics::Physics2DConfig physics_2d_config;
        physics_2d_config.gravity = {0.0f, -10.0f};
        Check(physics_2d.Initialize(physics_2d_config),
            "2D physics world should initialize for World sync tests");

        Stratium::World world;
        Check(world.AttachPhysicsWorld(physics_3d), "World should attach its 3D physics world");
        Check(world.AttachPhysics2DWorld(physics_2d), "World should attach its 2D physics world");

        const auto dynamic_entity = world.CreateEntity();
        world.AddTransform(dynamic_entity).SetLocalPosition({1.0f, 5.0f, 7.0f});
        world.TryGetTransform(dynamic_entity)->SetLocalRotation(
            glm::quat{std::cos(0.25f), 0.0f, 0.0f, std::sin(0.25f)});
        Stratium::Physics::Body2DSettings dynamic_settings;
        dynamic_settings.shape = Stratium::Physics::Shape2DType::Box;
        dynamic_settings.motion = Stratium::Physics::Body2DMotion::Dynamic;
        auto* dynamic_body = world.AddRigidBody2D(dynamic_entity, dynamic_settings);
        Check(dynamic_body != nullptr, "World should create a 2D body from its Transform");
        const auto dynamic_handle = dynamic_body->GetHandle();
        const auto initial_dynamic_state = physics_2d.GetBodyState(dynamic_handle);
        Check(initial_dynamic_state.has_value(), "new 2D body state should be readable");
        Check(std::abs(initial_dynamic_state->angle - 0.5f) < 0.001f,
            "World should initialize the 2D body rotation from the Transform");

        Check(world.StepPhysics(1.0f / 60.0f),
            "World should step both physics worlds and synchronize 2D bodies");
        const auto dynamic_state = physics_2d.GetBodyState(dynamic_handle);
        const auto* dynamic_transform = world.TryGetTransform(dynamic_entity);
        Check(dynamic_state.has_value(), "dynamic 2D body state should be readable");
        Check(dynamic_state->position.y < 5.0f, "2D body should move under gravity");
        Check(std::abs(dynamic_transform->GetLocalPosition().y - dynamic_state->position.y) < 0.0001f,
            "dynamic 2D body position should synchronize to its Transform");
        Check(dynamic_transform->GetLocalPosition().z == 7.0f,
            "2D body synchronization should preserve Transform depth");
        Check(std::abs(dynamic_transform->GetLocalRotation().z -
                       std::sin(dynamic_state->angle * 0.5f)) < 0.0001f,
            "dynamic 2D body rotation should synchronize to its Transform");

        const auto static_entity = world.CreateEntity();
        world.AddTransform(static_entity).SetLocalPosition({2.0f, 3.0f, 4.0f});
        Stratium::Physics::Body2DSettings static_settings;
        static_settings.motion = Stratium::Physics::Body2DMotion::Static;
        auto* static_body = world.AddRigidBody2D(static_entity, static_settings);
        Check(static_body != nullptr, "World should create a static 2D body");
        const auto static_handle = static_body->GetHandle();
        world.TryGetTransform(static_entity)->SetLocalPosition({6.0f, 3.0f, 4.0f});
        world.TryGetTransform(static_entity)->SetLocalRotation(
            glm::quat{std::cos(0.4f), 0.0f, 0.0f, std::sin(0.4f)});
        Check(world.StepPhysics(0.0f), "zero-delta step should synchronize static 2D bodies");
        const auto static_state = physics_2d.GetBodyState(static_handle);
        Check(static_state.has_value() && static_state->position.x == 6.0f,
            "static 2D body position should follow the authored Transform");
        Check(std::abs(static_state->angle - 0.8f) < 0.001f,
            "static 2D body rotation should follow the authored Transform");

        const auto parent = world.CreateEntity();
        world.AddTransform(parent);
        Check(!world.SetParent(dynamic_entity, parent),
            "2D physics entities should remain roots in the transform hierarchy");

        bool destroy_rejected = false;
        world.GetRegistry().Each<Stratium::RigidBody2D>(
            [&world, dynamic_entity, &destroy_rejected](
                Stratium::ECS::Entity,
                Stratium::RigidBody2D&) {
                try {
                    world.DestroyEntity(dynamic_entity);
                } catch (const std::logic_error&) {
                    destroy_rejected = true;
                }
            });
        Check(destroy_rejected,
            "entity destruction during 2D body iteration should be rejected");

        Check(world.RemoveRigidBody2D(static_entity), "World should remove 2D bodies explicitly");
        Check(!physics_2d.GetBodyState(static_handle).has_value(),
            "removing a RigidBody2D should release its Box2D body");
        Check(world.DestroyEntity(dynamic_entity), "World should destroy 2D body entities");
        Check(!physics_2d.GetBodyState(dynamic_handle).has_value(),
            "destroying an entity should release its 2D physics body");

        const auto persistent_entity = world.CreateEntity();
        world.AddTransform(persistent_entity).SetLocalPosition({0.0f, 2.0f, 0.0f});
        auto* persistent_body = world.AddRigidBody2D(persistent_entity, dynamic_settings);
        Check(persistent_body != nullptr, "World should create persistent 2D bodies");
        const auto old_handle = persistent_body->GetHandle();
        Check(world.DetachPhysics2DWorld(), "World should detach all 2D bodies");
        Check(!physics_2d.GetBodyState(old_handle),
            "detaching the 2D world should destroy its bodies");
        Check(world.AttachPhysics2DWorld(physics_2d),
            "World should recreate 2D bodies when reattaching");
        const auto new_handle = world.GetRegistry().Get<Stratium::RigidBody2D>(
            persistent_entity).GetHandle();
        Check(new_handle && physics_2d.GetBodyState(new_handle),
            "reattachment should restore 2D body handles from component settings");
        Check(!physics_2d.GetBodyState(old_handle),
            "2D reattachment should invalidate previous body generations");

        Check(world.DetachPhysics2DWorld(), "World should detach 2D bodies before shutdown");
        Check(world.DetachPhysicsWorld(), "World should detach 3D bodies before shutdown");
        physics_2d.Shutdown();
        physics_3d.Shutdown();
    }

    void TestClearReleasesWorldPhysicsBodies()
    {
        Stratium::Physics::PhysicsWorld physics;
        Check(physics.Initialize(), "3D physics should initialize for World::Clear test");

        Stratium::World world;
        Check(world.AttachPhysicsWorld(physics), "World should attach the 3D physics system");
        const auto entity = world.CreateEntity("Clear me");
        world.AddTransform(entity).SetLocalPosition({0.0f, 3.0f, 0.0f});
        Stratium::Physics::BodySettings settings;
        settings.motion = Stratium::Physics::BodyMotion::Dynamic;
        const auto* rigid_body = world.AddRigidBody(entity, settings);
        Check(rigid_body != nullptr, "World should create a body before clearing");
        const auto handle = rigid_body->GetHandle();
        Check(physics.GetBodyState(handle).has_value(), "body should exist before clearing");
        Check(world.Clear(), "World::Clear should remove every entity");
        Check(world.EntityCount() == 0, "World::Clear should empty the registry");
        Check(!physics.GetBodyState(handle),
            "World::Clear should release World-owned physics bodies");
        Check(world.DetachPhysicsWorld(), "World should detach after clearing");
        physics.Shutdown();
    }

} // namespace

int main()
{
    TestWorldEntityAndComponentLifecycle();
    TestTransformHierarchy();
    TestMeshRenderComponentLifecycle();
    TestPhysicsTransformSynchronization();
    TestPhysics2DTransformSynchronization();
    TestClearReleasesWorldPhysicsBodies();
    std::cout << "World tests passed.\n";
    return EXIT_SUCCESS;
}
