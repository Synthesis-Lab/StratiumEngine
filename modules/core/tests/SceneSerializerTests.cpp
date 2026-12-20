#include "StratiumEngine/Core/SceneSerializer.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SpriteSheet.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"
#include "StratiumEngine/Core/LuaScriptComponent.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestSceneRoundTripAndHierarchy()
    {
        Stratium::World source;
        const auto parent = source.CreateEntity("Root \"A\"");
        const auto child = source.CreateEntity("Child");
        auto& parent_transform = source.AddTransform(parent);
        parent_transform.SetLocalPosition({2.5f, -1.0f, 4.0f});
        parent_transform.SetLocalScale({2.0f, 1.0f, 0.5f});
        auto& child_transform = source.AddTransform(child);
        child_transform.SetLocalPosition({1.0f, 2.0f, 3.0f});
        child_transform.SetLocalRotation(glm::angleAxis(
            0.4f, glm::vec3{0.0f, 1.0f, 0.0f}));
        Check(source.SetParent(child, parent), "source hierarchy should be valid");

        std::string serialized;
        std::string error;
        Check(Stratium::SceneSerializer::Serialize(source, serialized, error),
            "valid World should serialize");
        Check(serialized.find("\"format\": \"stratium.scene\"") !=
                  std::string::npos &&
              serialized.find("\"version\": 1") != std::string::npos,
            "scene file should contain its JSON format identifier and version");

        Stratium::World target;
        target.CreateEntity("Existing");
        const bool deserialized =
            Stratium::SceneSerializer::Deserialize(target, serialized, error);
        Check(deserialized, error.c_str());
        Check(target.EntityCount() == 2, "loading should replace the existing World");
        const auto loaded_entities = target.GetRegistry().GetAliveEntities();
        Check(loaded_entities.size() == 2, "both serialized entities should be restored");

        Stratium::ECS::Entity loaded_parent{};
        Stratium::ECS::Entity loaded_child{};
        for (const auto entity : loaded_entities) {
            const auto name = target.GetEntityName(entity);
            if (name == "Root \"A\"") {
                loaded_parent = entity;
            } else if (name == "Child") {
                loaded_child = entity;
            }
        }
        Check(loaded_parent && loaded_child, "names including escaped quotes should round-trip");
        Check(target.TryGetTransform(loaded_child)->GetParent() == loaded_parent,
            "parent-child relationships should round-trip");
        const auto& actual = *target.TryGetTransform(loaded_parent);
        Check(glm::length(actual.GetLocalPosition() - glm::vec3{2.5f, -1.0f, 4.0f}) < 0.0001f,
            "local position should round-trip");
        Check(glm::length(actual.GetLocalScale() - glm::vec3{2.0f, 1.0f, 0.5f}) < 0.0001f,
            "local scale should round-trip");
    }

    void TestInvalidScenesDoNotReplaceWorld()
    {
        Stratium::World world;
        const auto original = world.CreateEntity("Keep");
        world.AddTransform(original);
        std::string error;

        Check(!Stratium::SceneSerializer::Deserialize(
                world, "STRATIUM_SCENE 99\nentities 0\n", error),
            "unsupported scene version should fail");
        Check(!error.empty(), "unsupported scene version should report an error");
        Check(world.EntityCount() == 1 && world.GetEntityName(original) == "Keep",
            "invalid scene must not replace the current World");

        const std::string cyclic =
            "STRATIUM_SCENE 1\nentities 2\n"
            "entity 0 \"A\" 0 0 0 0 0 0 1 1 1 1 1\n"
            "entity 1 \"B\" 0 0 0 0 0 0 1 1 1 1 0\n";
        Check(!Stratium::SceneSerializer::Deserialize(world, cyclic, error),
            "cyclic transform hierarchy should fail");
        Check(error.find("cycle") != std::string::npos,
            "cyclic hierarchy should explain the failure");
        Check(world.EntityCount() == 1 && world.GetEntityName(original) == "Keep",
            "invalid hierarchy must not replace the current World");

        Check(!Stratium::SceneSerializer::Deserialize(
                world,
                "STRATIUM_SCENE 1\nentities 1\n"
                "entity 0 \"Bad\" nan 0 0 0 0 0 1 1 1 1 -1\n",
                error),
            "non-finite Transform values should fail");
        Check(world.EntityCount() == 1, "malformed values must preserve the World");
    }

    void TestUnsupportedComponentsAreExplicit()
    {
        Stratium::World world;
        const auto entity = world.CreateEntity("Renderable");
        world.AddTransform(entity);
        world.GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
            entity, Stratium::Graphics::MeshRender{});
        std::string serialized;
        std::string error;
        Check(!Stratium::SceneSerializer::Serialize(world, serialized, error),
            "scene v1 must reject non-serializable GPU handles");
        Check(error.find("stable asset ID") != std::string::npos,
            "renderables without stable asset IDs should be rejected");

        Stratium::World physics_world;
        const auto physics_entity = physics_world.CreateEntity("Physics");
        physics_world.AddTransform(physics_entity);
        physics_world.GetRegistry().Emplace<Stratium::RigidBody2D>(physics_entity);
        Check(Stratium::SceneSerializer::Serialize(
                physics_world, serialized, error),
            "scene v4 should persist supported Physics component settings");

        Stratium::World custom_world;
        const auto custom_entity = custom_world.CreateEntity("Custom");
        custom_world.AddTransform(custom_entity);
        custom_world.GetRegistry().Emplace<int>(custom_entity, 42);
        Check(!Stratium::SceneSerializer::Serialize(custom_world, serialized, error),
            "unknown ECS component pools must not be silently omitted");
        Check(error.find("custom ECS") != std::string::npos,
            "unsupported custom components should produce an explicit error");
    }

    void TestSceneTypeCameraAndLightRoundTrip()
    {
        Stratium::World source;
        source.set_scene_type(Stratium::World::scene_type::three_dimensional);
        const auto camera = source.CreateEntity("Camera");
        source.AddTransform(camera).SetLocalPosition({0.0f, 0.0f, 8.0f});
        auto camera_component =
            Stratium::Graphics::camera_component{};
        camera_component.primary = true;
        camera_component.vertical_fov_radians = 1.0f;
        source.GetRegistry().Emplace<Stratium::Graphics::camera_component>(
            camera, camera_component);
        const auto light = source.CreateEntity("Light");
        source.AddTransform(light);
        auto light_component = Stratium::Graphics::light_component{};
        light_component.type = Stratium::Graphics::light_type::point;
        light_component.color = {0.5f, 0.75f, 1.0f};
        light_component.intensity = 3.0f;
        source.GetRegistry().Emplace<Stratium::Graphics::light_component>(
            light, light_component);
        const auto cube = source.CreateEntity("Cube");
        source.AddTransform(cube);
        source.GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
            cube, Stratium::Graphics::MeshRender{{}, true, "cube"});

        std::string serialized;
        std::string error;
        Check(Stratium::SceneSerializer::Serialize(source, serialized, error),
            "3D scene with camera and light should serialize");
        Stratium::World target;
        Check(Stratium::SceneSerializer::Deserialize(
                  target, serialized, error),
              error.c_str());
        Check(target.get_scene_type() ==
                  Stratium::World::scene_type::three_dimensional,
              "3D scene type should round-trip");
        const auto entities = target.GetRegistry().GetAliveEntities();
        Check(entities.size() == 3, "all default scene entities should round-trip");
        bool camera_restored = false;
        bool light_restored = false;
        for (const auto entity : entities) {
            if (const auto* camera = target.GetRegistry().TryGet<
                    Stratium::Graphics::camera_component>(entity)) {
                camera_restored = camera->primary &&
                    std::abs(camera->vertical_fov_radians - 1.0f) < 0.0001f;
            }
            if (const auto* light = target.GetRegistry().TryGet<
                    Stratium::Graphics::light_component>(entity)) {
                light_restored = light->type ==
                        Stratium::Graphics::light_type::point &&
                    std::abs(light->intensity - 3.0f) < 0.0001f &&
                    std::abs(light->color.y - 0.75f) < 0.0001f;
            }
        }
        Check(camera_restored, "camera settings should round-trip");
        Check(light_restored, "light settings should round-trip");
    }

    void TestMixedSceneTypesAreRejected()
    {
        Stratium::World world;
        const auto entity = world.CreateEntity("3D renderable in 2D scene");
        world.AddTransform(entity);
        world.GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
            entity,
            Stratium::Graphics::MeshRender{{}, true, "mesh:cube"});
        std::string serialized;
        std::string error;
        Check(!Stratium::SceneSerializer::Serialize(
                  world, serialized, error),
              "2D scenes must reject 3D renderables");
        Check(error.find("scene type") != std::string::npos,
              "mixed scene-type failure should explain the mismatch");
    }

    void TestPhysicsSettingsRoundTripAndTransactionalLoad()
    {
        Stratium::Physics::PhysicsWorld source_physics;
        Stratium::Physics::PhysicsConfig physics_config;
        physics_config.worker_threads = 1;
        Check(source_physics.Initialize(physics_config),
            "source 3D Physics world should initialize");
        Stratium::Physics::Physics2DWorld source_physics_2d;
        Check(source_physics_2d.Initialize(),
            "source 2D Physics world should initialize");

        Stratium::World source;
        Check(source.AttachPhysicsWorld(source_physics),
            "source World should attach to 3D Physics");
        Check(source.AttachPhysics2DWorld(source_physics_2d),
            "source World should attach to 2D Physics");
        const auto entity_3d = source.CreateEntity("3D Body");
        source.AddTransform(entity_3d).SetLocalPosition({2.0f, 4.0f, 6.0f});
        Stratium::Physics::BodySettings settings_3d;
        settings_3d.shape = Stratium::Physics::ShapeType::Sphere;
        settings_3d.motion = Stratium::Physics::BodyMotion::Dynamic;
        settings_3d.radius = 0.625f;
        settings_3d.mass = 3.25f;
        settings_3d.friction = 0.35f;
        settings_3d.restitution = 0.45f;
        Check(source.AddRigidBody(entity_3d, settings_3d) != nullptr,
            "source World should create a configured 3D Physics body");
        const auto source_handle_3d =
            source.GetRegistry().Get<Stratium::RigidBody>(entity_3d).GetHandle();
        Check(source_physics.SetLinearVelocity(source_handle_3d, {7.0f, 8.0f, 9.0f}),
            "source 3D body should accept a runtime velocity");

        const auto entity_2d = source.CreateEntity("2D Body");
        source.AddTransform(entity_2d).SetLocalPosition({-3.0f, 5.0f, 0.0f});
        Stratium::Physics::Body2DSettings settings_2d;
        settings_2d.shape = Stratium::Physics::Shape2DType::Circle;
        settings_2d.motion = Stratium::Physics::Body2DMotion::Dynamic;
        settings_2d.radius = 1.375f;
        settings_2d.density = 2.25f;
        settings_2d.friction = 0.55f;
        settings_2d.restitution = 0.65f;
        settings_2d.gravity_scale = 0.75f;
        settings_2d.fixed_rotation = true;
        Check(source.AddRigidBody2D(entity_2d, settings_2d) != nullptr,
            "source World should create a configured 2D Physics body");
        const auto source_handle_2d =
            source.GetRegistry().Get<Stratium::RigidBody2D>(entity_2d).GetHandle();
        Check(source_physics_2d.SetLinearVelocity(source_handle_2d, {4.0f, 5.0f}),
            "source 2D body should accept a runtime velocity");

        std::string serialized;
        std::string error;
        Check(Stratium::SceneSerializer::Serialize(source, serialized, error),
            "3D and 2D Physics settings should serialize");
        Check(serialized.find("\"version\": 1") != std::string::npos,
            "Physics scenes should use JSON schema version 1");

        Stratium::Physics::PhysicsWorld target_physics;
        Check(target_physics.Initialize(physics_config),
            "target 3D Physics world should initialize");
        Stratium::Physics::Physics2DWorld target_physics_2d;
        Check(target_physics_2d.Initialize(),
            "target 2D Physics world should initialize");
        Stratium::World target;
        Check(target.AttachPhysicsWorld(target_physics),
            "target World should attach to 3D Physics");
        Check(target.AttachPhysics2DWorld(target_physics_2d),
            "target World should attach to 2D Physics");
        const auto old_entity = target.CreateEntity("Keep on failed load");
        target.AddTransform(old_entity);
        auto* old_body = target.AddRigidBody(old_entity, {});
        Check(old_body != nullptr, "target World should create its existing body");
        const auto old_handle = old_body->GetHandle();

        std::string malformed = serialized;
        const auto invalid_radius = malformed.find("\"radius\": 0.625");
        Check(invalid_radius != std::string::npos,
            "serialized scene should contain the chosen 3D sphere radius");
        malformed.replace(invalid_radius, std::string{"\"radius\": 0.625"}.size(),
            "\"radius\": -1");
        Check(!Stratium::SceneSerializer::Deserialize(target, malformed, error),
            "invalid Physics shape data should be rejected");
        Check(target.EntityCount() == 1 &&
              target.GetEntityName(old_entity) == "Keep on failed load" &&
              target_physics.GetBodyState(old_handle).has_value(),
            "invalid Physics data must preserve the World and its live bodies");

        Check(Stratium::SceneSerializer::Deserialize(target, serialized, error),
            "valid Physics scene should deserialize and recreate runtime bodies");
        Check(!target_physics.GetBodyState(old_handle).has_value(),
            "replacing a scene should destroy the old Physics body");
        const auto loaded_entities = target.GetRegistry().GetAliveEntities();
        Stratium::ECS::Entity loaded_3d{};
        Stratium::ECS::Entity loaded_2d{};
        for (const auto entity : loaded_entities) {
            const auto name = target.GetEntityName(entity);
            if (name == "3D Body") {
                loaded_3d = entity;
            } else if (name == "2D Body") {
                loaded_2d = entity;
            }
        }
        Check(loaded_3d && loaded_2d,
            "Physics scene entities should be restored by name");
        const auto& loaded_settings_3d =
            target.GetRegistry().Get<Stratium::RigidBody>(loaded_3d).GetSettings();
        Check(loaded_settings_3d.shape == settings_3d.shape &&
              loaded_settings_3d.motion == settings_3d.motion &&
              loaded_settings_3d.radius == settings_3d.radius &&
              loaded_settings_3d.mass == settings_3d.mass &&
              loaded_settings_3d.friction == settings_3d.friction &&
              loaded_settings_3d.restitution == settings_3d.restitution,
            "3D Physics shape, motion, and material settings should round-trip");
        const auto& loaded_settings_2d =
            target.GetRegistry().Get<Stratium::RigidBody2D>(loaded_2d).GetSettings();
        Check(loaded_settings_2d.shape == settings_2d.shape &&
              loaded_settings_2d.motion == settings_2d.motion &&
              loaded_settings_2d.radius == settings_2d.radius &&
              loaded_settings_2d.density == settings_2d.density &&
              loaded_settings_2d.friction == settings_2d.friction &&
              loaded_settings_2d.restitution == settings_2d.restitution &&
              loaded_settings_2d.gravity_scale == settings_2d.gravity_scale &&
              loaded_settings_2d.fixed_rotation == settings_2d.fixed_rotation,
            "2D Physics shape, motion, and material settings should round-trip");
        Check(target.GetRegistry().Get<Stratium::RigidBody>(loaded_3d).GetHandle() &&
              target_physics.GetBodyState(
                  target.GetRegistry().Get<Stratium::RigidBody>(loaded_3d)
                      .GetHandle()).has_value(),
            "restored 3D Physics component should own a live runtime body");
        Check(target.GetRegistry().Get<Stratium::RigidBody2D>(loaded_2d).GetHandle() &&
              target_physics_2d.GetBodyState(
                  target.GetRegistry().Get<Stratium::RigidBody2D>(loaded_2d)
                      .GetHandle()).has_value(),
            "restored 2D Physics component should own a live runtime body");
        const auto restored_state_3d = target_physics.GetBodyState(
            target.GetRegistry().Get<Stratium::RigidBody>(loaded_3d).GetHandle());
        const auto restored_state_2d = target_physics_2d.GetBodyState(
            target.GetRegistry().Get<Stratium::RigidBody2D>(loaded_2d).GetHandle());
        Check(restored_state_3d &&
              glm::length(restored_state_3d->linear_velocity) < 0.0001f &&
              restored_state_2d &&
              glm::length(restored_state_2d->linear_velocity) < 0.0001f,
            "loading Physics settings should not restore transient body velocities");

        Stratium::World deferred;
        Check(Stratium::SceneSerializer::Deserialize(deferred, serialized, error),
            "Physics settings should load before a Physics world is attached");
        auto& deferred_body =
            deferred.GetRegistry().Get<Stratium::RigidBody>(deferred.GetRegistry()
                .GetAliveEntities().front());
        Check(!deferred_body.GetHandle(),
            "detached Physics components should not serialize runtime handles");
        Check(deferred.AttachPhysicsWorld(target_physics),
            "attaching Physics later should create deferred 3D bodies");
        Check(deferred.AttachPhysics2DWorld(target_physics_2d),
            "attaching Physics later should create deferred 2D bodies");
        Check(deferred.DetachPhysicsWorld(),
            "deferred 3D Physics bodies should detach cleanly");
        Check(deferred.DetachPhysics2DWorld(),
            "deferred 2D Physics bodies should detach cleanly");

        Check(target.DetachPhysicsWorld(),
            "target World should release restored 3D bodies");
        Check(target.DetachPhysics2DWorld(),
            "target World should release restored 2D bodies");
        Check(source.DetachPhysicsWorld(),
            "source World should release 3D bodies");
        Check(source.DetachPhysics2DWorld(),
            "source World should release 2D bodies");
    }

    void TestRenderableAssetReferencesRoundTrip()
    {
        std::string error;
        Stratium::World source_3d;
        source_3d.set_scene_type(Stratium::World::scene_type::three_dimensional);
        const auto entity_3d = source_3d.CreateEntity("Renderable 3D");
        source_3d.AddTransform(entity_3d).SetLocalPosition({3.0f, 4.0f, 0.0f});
        source_3d.GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
            entity_3d,
            Stratium::Graphics::MeshRender{
                {7, 2}, false, "gltf://models/ship.glb#0/0", {11, 4}});
        std::string serialized_3d;
        Check(Stratium::SceneSerializer::Serialize(
                 source_3d, serialized_3d, error),
            "3D renderable with a stable ID should serialize");
        Stratium::World loaded_3d;
        Check(Stratium::SceneSerializer::Deserialize(
                 loaded_3d, serialized_3d, error),
            "3D asset reference should deserialize");
        const auto loaded_entity_3d =
            loaded_3d.GetRegistry().GetAliveEntities().front();
        const auto& mesh_3d = loaded_3d.GetRegistry().Get<
            Stratium::Graphics::MeshRender>(loaded_entity_3d);
        Check(
            mesh_3d.asset_id == "gltf://models/ship.glb#0/0" &&
                !mesh_3d.visible,
            "GLB mesh asset ID and visibility should round-trip");
        Check(!mesh_3d.mesh,
            "GPU mesh handles must not be persisted in the scene file");
        Check(!mesh_3d.texture,
            "GPU material texture handles must not be persisted in the scene file");

        Stratium::World source_2d;
        const auto entity_2d = source_2d.CreateEntity("Renderable 2D");
        source_2d.AddTransform(entity_2d).SetLocalPosition({3.0f, 4.0f, 0.0f});
        source_2d.GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(
            entity_2d,
            Stratium::Graphics::MeshRender2D{
                {9, 3}, 12, true, "mesh:ui-panel", {},
                "sprites/ui-panel.png", {0.8f, 0.9f, 1.0f, 0.75f}});
        source_2d.GetRegistry().Emplace<Stratium::Graphics::SpriteSheet>(
            entity_2d,
            Stratium::Graphics::SpriteSheet{
                "sprites/ui-panel.png.sprites.json",
                4, 2, 7, 3, 12.0f, 0.0f,
                true, true, true, true});
        std::string serialized_2d;
        Check(Stratium::SceneSerializer::Serialize(
                  source_2d, serialized_2d, error),
            "2D renderable with a stable ID should serialize");
        Stratium::World loaded_2d;
        Check(Stratium::SceneSerializer::Deserialize(
                  loaded_2d, serialized_2d, error),
            "2D asset reference should deserialize");
        const auto loaded_entity_2d =
            loaded_2d.GetRegistry().GetAliveEntities().front();
        const auto& mesh_2d = loaded_2d.GetRegistry().Get<
            Stratium::Graphics::MeshRender2D>(loaded_entity_2d);
        Check(mesh_2d.asset_id == "mesh:ui-panel" && mesh_2d.layer == 12 &&
              mesh_2d.visible,
            "2D stable asset ID, layer, and visibility should round-trip");
        Check(mesh_2d.texture_asset_id == "sprites/ui-panel.png" &&
              glm::length(mesh_2d.tint - glm::vec4{0.8f, 0.9f, 1.0f, 0.75f}) <
                  0.0001f,
            "sprite texture asset path and tint should round-trip");
        Check(!mesh_2d.texture,
            "GPU texture handles must not be persisted in the scene file");
        Check(!mesh_2d.mesh,
            "2D GPU mesh handles must not be persisted in the scene file");
        const auto& sprite_sheet =
            loaded_2d.GetRegistry().Get<Stratium::Graphics::SpriteSheet>(
                loaded_entity_2d);
        Check(
            sprite_sheet.metadata_asset_id ==
                "sprites/ui-panel.png.sprites.json" &&
                sprite_sheet.columns == 4 && sprite_sheet.rows == 2 &&
                sprite_sheet.frame_count == 7 &&
                sprite_sheet.current_frame == 3 &&
                sprite_sheet.frames_per_second == 12.0f &&
                sprite_sheet.playing && sprite_sheet.loop &&
                sprite_sheet.ping_pong && sprite_sheet.reverse,
            "Sprite Sheet metadata and playback state should round-trip");
        const auto texture_region = sprite_sheet.GetTextureRegion();
        Check(
            std::abs(texture_region.x - 0.75f) < 0.0001f &&
                std::abs(texture_region.y - 0.0f) < 0.0001f &&
                std::abs(texture_region.z - 0.25f) < 0.0001f &&
                std::abs(texture_region.w - 0.5f) < 0.0001f,
            "Sprite Sheet frame should map to the expected UV region");
    }

    void TestVersionOneSceneCompatibility()
    {
        const std::string version_one =
            "STRATIUM_SCENE 1\nentities 1\n"
            "entity 0 \"Legacy\" 0 0 0 0 0 0 1 1 1 1 -1\n";
        Stratium::World world;
        std::string error;
        Check(Stratium::SceneSerializer::Deserialize(world, version_one, error),
            "version one Transform-only scenes should remain loadable");
        Check(world.EntityCount() == 1,
            "legacy scenes should restore their entity");

        const std::string version_two =
            "STRATIUM_SCENE 2\nentities 1\n"
            "entity 0 \"Legacy Sprite\" 0 0 0 0 0 0 1 1 1 1 -1 "
            "\"\" 1 \"mesh:quad\" 0 1\n";
        Check(Stratium::SceneSerializer::Deserialize(world, version_two, error),
            "version two mesh scenes should remain loadable");
        const auto loaded_entity = world.GetRegistry().GetAliveEntities().front();
        const auto& mesh = world.GetRegistry().Get<
            Stratium::Graphics::MeshRender2D>(loaded_entity);
        Check(mesh.asset_id == "mesh:quad" && mesh.texture_asset_id.empty(),
            "version two 2D meshes should load without a sprite texture");

        const std::string version_three =
            "STRATIUM_SCENE 3\nentities 1\n"
            "entity 0 \"Legacy Sprite\" 0 0 0 0 0 0 1 1 1 1 -1 "
            "\"\" 1 \"mesh:quad\" 0 1 \"sprites/legacy.png\" "
            "1 1 1 1\n";
        Check(Stratium::SceneSerializer::Deserialize(world, version_three, error),
            "version three sprite scenes should remain loadable");
        const auto version_three_entity =
            world.GetRegistry().GetAliveEntities().front();
        const auto& version_three_sprite = world.GetRegistry().Get<
            Stratium::Graphics::MeshRender2D>(version_three_entity);
        Check(version_three_sprite.texture_asset_id == "sprites/legacy.png",
            "version three scenes should preserve legacy sprite asset paths");

        const std::string version_four =
            "STRATIUM_SCENE 4\nentities 1\n"
            "entity 0 \"Legacy Physics\" 0 0 0 0 0 0 1 1 1 1 -1 "
            "\"\" 1 \"\" 0 1 \"\" 1 1 1 1 0 0\n";
        Check(Stratium::SceneSerializer::Deserialize(world, version_four, error),
            "version four scenes should remain loadable");
        Check(world.EntityCount() == 1,
            "version four loading should replace the previous World");

        const std::string version_five =
            "STRATIUM_SCENE 5\nentities 1\n"
            "entity 0 \"Legacy v5\" 0 0 0 0 0 0 1 1 1 1 -1 "
            "\"\" 1 \"\" 0 1 \"\" 1 1 1 1 0 0 0\n";
        Check(Stratium::SceneSerializer::Deserialize(world, version_five, error),
            "version five text scenes should remain loadable");
        Check(world.GetEntityName(world.GetRegistry().GetAliveEntities().front()) ==
                  "Legacy v5",
            "version five compatibility should restore scene content");
        Check(world.get_scene_type() ==
                  Stratium::World::scene_type::two_dimensional,
            "legacy scenes without renderables should default to 2D");

        const std::string version_five_3d =
            "STRATIUM_SCENE 5\nentities 1\n"
            "entity 0 \"Legacy 3D\" 0 0 0 0 0 0 1 1 1 1 -1 "
            "\"cube\" 1 \"\" 0 1 \"\" 1 1 1 1 0 0 0\n";
        Check(Stratium::SceneSerializer::Deserialize(
                  world, version_five_3d, error),
            "version five 3D scenes should remain loadable");
        Check(world.get_scene_type() ==
                  Stratium::World::scene_type::three_dimensional,
            "legacy 3D scenes should infer their scene type");
    }

    void TestJsonSchemaValidationAndDiagnostics()
    {
        Stratium::World world;
        const auto keep = world.CreateEntity("Keep");
        world.AddTransform(keep);
        std::string error;

        const std::string unsupported_version =
            R"({"format":"stratium.scene","version":2,"entities":[]})";
        Check(!Stratium::SceneSerializer::Deserialize(
                  world, unsupported_version, error),
            "unknown JSON scene schema versions should be rejected");
        Check(error.find("version") != std::string::npos &&
                  world.EntityCount() == 1 &&
                  world.GetEntityName(keep) == "Keep",
            "unsupported JSON versions should report an error without replacing the World");

        const std::string malformed_json =
            "{\"format\":\"stratium.scene\",\"version\":1,\"entities\":[";
        Check(!Stratium::SceneSerializer::Deserialize(
                  world, malformed_json, error),
            "malformed JSON syntax should fail");
        Check(error.find("line") != std::string::npos &&
                  error.find("column") != std::string::npos,
            "JSON syntax errors should include line and column diagnostics");
        Check(world.EntityCount() == 1 && world.GetEntityName(keep) == "Keep",
            "JSON syntax errors must preserve the current World");

        const std::string malformed_transform = R"({
            "format": "stratium.scene",
            "version": 1,
            "entities": [{
                "name": "Bad Transform",
                "parent": null,
                "transform": {
                    "position": [0, 0],
                    "rotation": [0, 0, 0, 1],
                    "scale": [1, 1, 1]
                },
                "components": {}
            }]
        })";
        Check(!Stratium::SceneSerializer::Deserialize(
                  world, malformed_transform, error),
            "wrong JSON vector dimensions should be rejected");
        Check(error.find("position") != std::string::npos,
            "invalid JSON data should identify the failing field");
        Check(world.EntityCount() == 1 && world.GetEntityName(keep) == "Keep",
            "invalid JSON data must preserve the current World");
    }

    void TestLuaScriptComponentRoundTripAndValidation()
    {
        Stratium::World source;
        const auto entity = source.CreateEntity("Scripted");
        source.AddTransform(entity);
        source.GetRegistry().Emplace<Stratium::LuaScriptComponent>(
            entity, Stratium::LuaScriptComponent{"assets/scripts/player.lua", false});

        std::string serialized;
        std::string error;
        Check(Stratium::SceneSerializer::Serialize(source, serialized, error),
            "valid Lua Script component should serialize");
        Stratium::World target;
        Check(Stratium::SceneSerializer::Deserialize(target, serialized, error),
            "valid Lua Script component should deserialize");
        const auto loaded_entity = target.GetRegistry().GetAliveEntities().front();
        const auto& script = target.GetRegistry().Get<
            Stratium::LuaScriptComponent>(loaded_entity);
        Check(script.asset_id == "assets/scripts/player.lua" && !script.enabled,
            "Lua Script asset ID and enabled state should round-trip");

        auto invalid_scene = serialized;
        const auto asset_id_position = invalid_scene.find("assets/scripts/player.lua");
        Check(asset_id_position != std::string::npos,
            "serialized scene should contain the script asset ID");
        invalid_scene.replace(
            asset_id_position,
            std::string{"assets/scripts/player.lua"}.size(),
            "../outside.lua");
        Check(!Stratium::SceneSerializer::Deserialize(target, invalid_scene, error),
            "Lua Script asset paths escaping the assets directory should be rejected");
        Check(target.EntityCount() == 1 &&
              target.GetRegistry().Get<Stratium::LuaScriptComponent>(
                  target.GetRegistry().GetAliveEntities().front()).asset_id ==
                  "assets/scripts/player.lua",
            "invalid Lua Script data must not replace the current World");

        source.GetRegistry().Get<Stratium::LuaScriptComponent>(entity).asset_id =
            "assets/../outside.lua";
        Check(!Stratium::SceneSerializer::Serialize(source, serialized, error),
            "Lua Script components with path traversal should not serialize");
    }

    void TestSaveAndLoadFiles()
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto path = std::filesystem::temp_directory_path() /
            ("StratiumScene-" + std::to_string(stamp) + ".scene");
        Stratium::World source;
        const auto entity = source.CreateEntity("File round-trip");
        source.AddTransform(entity).SetLocalPosition({1.0f, 2.0f, 3.0f});
        std::string error;
        Check(Stratium::SceneSerializer::Save(source, path, error),
            "scene should save to a file");
        std::ifstream original_file(path, std::ios::binary);
        const std::string original_contents{
            std::istreambuf_iterator<char>{original_file},
            std::istreambuf_iterator<char>{}};
        Check(original_file.is_open() && !original_file.bad(),
            "saved scene should be readable");
        original_file.close();
        source.GetRegistry().Emplace<int>(entity, 42);
        Check(!Stratium::SceneSerializer::Save(source, path, error),
            "unsupported scene data should not be saved");
        std::ifstream preserved_file(path, std::ios::binary);
        const std::string preserved_contents{
            std::istreambuf_iterator<char>{preserved_file},
            std::istreambuf_iterator<char>{}};
        Check(preserved_file.is_open() && !preserved_file.bad() &&
              preserved_contents == original_contents,
            "failed save should preserve the existing scene file");
        preserved_file.close();
        source.GetRegistry().Remove<int>(entity);
        source.TryGetTransform(entity)->SetLocalPosition({4.0f, 5.0f, 6.0f});
        Check(Stratium::SceneSerializer::Save(source, path, error),
            "saving over an existing scene file should replace it");

        Stratium::World target;
        Check(Stratium::SceneSerializer::Load(target, path, error),
            "scene should load from a file");
        Check(target.EntityCount() == 1, "loaded file should recreate its entities");
        const auto loaded_entity = target.GetRegistry().GetAliveEntities().front();
        Check(target.GetEntityName(loaded_entity) == "File round-trip",
            "scene file should preserve entity names");
        Check(glm::length(
                target.TryGetTransform(loaded_entity)->GetLocalPosition() -
                glm::vec3{4.0f, 5.0f, 6.0f}) < 0.0001f,
            "replaced scene file should preserve the latest Transform values");
        std::error_code remove_error;
        std::filesystem::remove(path, remove_error);
        Check(!remove_error, "temporary scene file should be removed");
    }

} // namespace

int main()
{
    TestSceneRoundTripAndHierarchy();
    TestInvalidScenesDoNotReplaceWorld();
    TestUnsupportedComponentsAreExplicit();
    TestSceneTypeCameraAndLightRoundTrip();
    TestMixedSceneTypesAreRejected();
    TestPhysicsSettingsRoundTripAndTransactionalLoad();
    TestRenderableAssetReferencesRoundTrip();
    TestVersionOneSceneCompatibility();
    TestJsonSchemaValidationAndDiagnostics();
    TestLuaScriptComponentRoundTripAndValidation();
    TestSaveAndLoadFiles();
    std::cout << "Scene serializer tests passed.\n";
    return EXIT_SUCCESS;
}
