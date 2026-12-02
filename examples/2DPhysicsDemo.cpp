#include "StratiumEngine/Core/Core.hpp"
#include "StratiumEngine/Graphics/Renderer.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string_view>

namespace {

    bool ParseFrameLimit(int argc, char** argv, std::uint32_t& frame_limit)
    {
        if (argc == 1) {
            return true;
        }
        if (argc != 2) {
            return false;
        }
        constexpr std::string_view prefix = "--frames=";
        const std::string_view argument{argv[1]};
        if (!argument.starts_with(prefix)) {
            return false;
        }
        const auto value = argument.substr(prefix.size());
        const auto result = std::from_chars(value.data(), value.data() + value.size(), frame_limit);
        return result.ec == std::errc{} && result.ptr == value.data() + value.size() &&
               frame_limit > 0;
    }

    bool DrawEntity(
        Stratium::Engine& engine,
        Stratium::ECS::Entity entity,
        Stratium::Graphics::MeshHandle mesh,
        const glm::mat4& projection)
    {
        const auto* transform = engine.GetWorld().TryGetTransform(entity);
        return transform && engine.GetRenderer().DrawMesh2D(
            mesh,
            projection * transform->GetWorldMatrix());
    }

} // namespace

int main(int argc, char** argv)
{
    std::uint32_t frame_limit = 0;
    if (!ParseFrameLimit(argc, argv, frame_limit)) {
        std::cerr << "Usage: StratiumEngine.2D.Demo [--frames=<positive count>]\n";
        return 2;
    }

    Stratium::Engine engine;
    Stratium::Graphics::RendererConfig renderer_config;
    renderer_config.window_title = "Stratium Engine - Vulkan 2D Physics";
    renderer_config.window_width = 960;
    renderer_config.window_height = 540;
    renderer_config.clear_color = {0.035f, 0.045f, 0.075f, 1.0f};
    if (!engine.Initialize(renderer_config)) {
        std::cerr << "Engine initialization failed: " << engine.GetLastError() << '\n';
        return 1;
    }
    std::cout << "SDL_GPU driver: " << engine.GetRenderer().GetGPUDriverName() << '\n';

    auto& world = engine.GetWorld();
    Stratium::Physics::Body2DSettings ground_settings;
    ground_settings.shape = Stratium::Physics::Shape2DType::Box;
    ground_settings.motion = Stratium::Physics::Body2DMotion::Static;
    ground_settings.position = {0.0f, -3.4f};
    ground_settings.half_extents = {7.0f, 0.35f};
    const auto ground_entity = world.CreateEntity();
    world.AddTransform(ground_entity).SetLocalPosition(
        {ground_settings.position.x, ground_settings.position.y, 0.0f});
    if (!world.AddRigidBody2D(ground_entity, ground_settings)) {
        std::cerr << "Could not create ground: " << world.GetLastError() << '\n';
        engine.Shutdown();
        return 1;
    }

    Stratium::Physics::Body2DSettings box_settings;
    box_settings.shape = Stratium::Physics::Shape2DType::Box;
    box_settings.motion = Stratium::Physics::Body2DMotion::Dynamic;
    box_settings.position = {0.0f, 2.5f};
    box_settings.half_extents = {0.55f, 0.55f};
    box_settings.density = 1.0f;
    box_settings.friction = 0.45f;
    const auto box_entity = world.CreateEntity();
    world.AddTransform(box_entity).SetLocalPosition(
        {box_settings.position.x, box_settings.position.y, 0.0f});
    if (!world.AddRigidBody2D(box_entity, box_settings)) {
        std::cerr << "Could not create dynamic box: " << world.GetLastError() << '\n';
        engine.Shutdown();
        return 1;
    }

    const Stratium::Graphics::Vertex2D ground_vertices[] = {
        {{-7.0f, -0.35f}, {0.18f, 0.48f, 0.64f, 1.0f}},
        {{ 7.0f, -0.35f}, {0.18f, 0.48f, 0.64f, 1.0f}},
        {{ 7.0f,  0.35f}, {0.28f, 0.72f, 0.82f, 1.0f}},
        {{-7.0f, -0.35f}, {0.18f, 0.48f, 0.64f, 1.0f}},
        {{ 7.0f,  0.35f}, {0.28f, 0.72f, 0.82f, 1.0f}},
        {{-7.0f,  0.35f}, {0.28f, 0.72f, 0.82f, 1.0f}}
    };
    const Stratium::Graphics::Vertex2D box_vertices[] = {
        {{-0.55f, -0.55f}, {0.95f, 0.38f, 0.22f, 1.0f}},
        {{ 0.55f, -0.55f}, {0.95f, 0.38f, 0.22f, 1.0f}},
        {{ 0.55f,  0.55f}, {1.0f, 0.72f, 0.30f, 1.0f}},
        {{-0.55f, -0.55f}, {0.95f, 0.38f, 0.22f, 1.0f}},
        {{ 0.55f,  0.55f}, {1.0f, 0.72f, 0.30f, 1.0f}},
        {{-0.55f,  0.55f}, {1.0f, 0.72f, 0.30f, 1.0f}}
    };
    const auto ground_mesh = engine.GetRenderer().CreateMesh2D(ground_vertices);
    const auto box_mesh = engine.GetRenderer().CreateMesh2D(box_vertices);
    if (!ground_mesh || !box_mesh) {
        std::cerr << "Could not create 2D meshes: " << engine.GetRenderer().GetLastError() << '\n';
        engine.Shutdown();
        return 1;
    }

    const glm::mat4 projection = glm::ortho(-8.0f, 8.0f, 4.5f, -4.5f);
    std::uint32_t rendered_frames = 0;
    while (!engine.IsQuitRequested() && (frame_limit == 0 || rendered_frames < frame_limit)) {
        if (!engine.PollEvents()) {
            std::cerr << "Could not process window events.\n";
            engine.Shutdown();
            return 1;
        }
        if (engine.IsQuitRequested()) {
            break;
        }
        if (!engine.Tick()) {
            std::cerr << "Engine tick failed: " << engine.GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }

        const auto frame = engine.BeginFrame();
        if (frame == Stratium::Graphics::FrameResult::Skipped) {
            continue;
        }
        if (frame == Stratium::Graphics::FrameResult::Error) {
            std::cerr << "Could not begin frame: " << engine.GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }

        if (!DrawEntity(engine, ground_entity, ground_mesh, projection) ||
            !DrawEntity(engine, box_entity, box_mesh, projection)) {
            std::cerr << "2D draw failed: " << engine.GetRenderer().GetLastError() << '\n';
            engine.EndFrame();
            engine.Shutdown();
            return 1;
        }
        if (!engine.EndFrame()) {
            std::cerr << "Could not present frame: " << engine.GetRenderer().GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }
        ++rendered_frames;
    }

    std::cout << "Presented " << rendered_frames << " Vulkan frames.\n";
    if (frame_limit > 0) {
        const auto& rigid_body = world.GetRegistry().Get<Stratium::RigidBody2D>(box_entity);
        const auto state = engine.GetPhysics2D().GetBodyState(rigid_body.GetHandle());
        const auto* transform = world.TryGetTransform(box_entity);
        if (!state || !transform || state->position.y >= box_settings.position.y ||
            std::abs(transform->GetLocalPosition().y - state->position.y) > 0.0001f) {
            std::cerr << "2D physics did not move and synchronize the rendered body.\n";
            engine.Shutdown();
            return 1;
        }
        std::cout << "Synchronized 2D body position: "
                  << state->position.x << ", " << state->position.y << '\n';
    }
    engine.Shutdown();
    return 0;
}
