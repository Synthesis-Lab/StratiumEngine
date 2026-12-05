#include "StratiumEngine/Core/Core.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string_view>

#include <glm/gtc/quaternion.hpp>

namespace {

    constexpr int WindowWidth = 960;
    constexpr int WindowHeight = 540;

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

    Stratium::Graphics::MeshHandle CreateRectangle(
        Stratium::Graphics::Renderer& renderer,
        float width,
        float height,
        const glm::vec4& color)
    {
        const float half_width = width * 0.5f;
        const float half_height = height * 0.5f;
        const Stratium::Graphics::Vertex2D vertices[] = {
            {{-half_width, -half_height}, color},
            {{ half_width, -half_height}, color},
            {{ half_width,  half_height}, color},
            {{-half_width, -half_height}, color},
            {{ half_width,  half_height}, color},
            {{-half_width,  half_height}, color}
        };
        return renderer.CreateMesh2D(vertices);
    }

} // namespace

int main(int argc, char** argv)
{
    std::uint32_t frame_limit = 0;
    if (!ParseFrameLimit(argc, argv, frame_limit)) {
        std::cerr << "Usage: StratiumEngine.2D.Renderer.Demo [--frames=<positive count>]\n";
        return 2;
    }

    Stratium::Engine engine;
    Stratium::Graphics::RendererConfig renderer_config;
    renderer_config.window_title = "Stratium Engine - Vulkan 2D Renderer";
    renderer_config.window_width = WindowWidth;
    renderer_config.window_height = WindowHeight;
    renderer_config.clear_color = {0.025f, 0.035f, 0.065f, 1.0f};
    if (!engine.Initialize(renderer_config)) {
        std::cerr << "Engine initialization failed: " << engine.GetLastError() << '\n';
        return 1;
    }
    if (engine.GetRenderer().GetGPUDriverName() != "vulkan") {
        std::cerr << "The 2D renderer demo requires SDL_GPU's Vulkan backend.\n";
        engine.Shutdown();
        return 1;
    }
    std::cout << "SDL_GPU driver: " << engine.GetRenderer().GetGPUDriverName() << '\n';

    auto& renderer = engine.GetRenderer();
    const auto floor = CreateRectangle(
        renderer, 860.0f, 90.0f, {0.12f, 0.28f, 0.43f, 1.0f});
    const auto panel = CreateRectangle(
        renderer, 280.0f, 180.0f, {0.12f, 0.42f, 0.48f, 0.92f});
    const auto moving_block = CreateRectangle(
        renderer, 96.0f, 96.0f, {0.97f, 0.43f, 0.18f, 1.0f});
    const Stratium::Graphics::Vertex2D triangle_vertices[] = {
        {{0.0f, -72.0f}, {0.96f, 0.82f, 0.28f, 1.0f}},
        {{72.0f, 58.0f}, {0.96f, 0.82f, 0.28f, 1.0f}},
        {{-72.0f, 58.0f}, {0.96f, 0.82f, 0.28f, 1.0f}}
    };
    const auto triangle = renderer.CreateMesh2D(triangle_vertices);
    if (!floor || !panel || !moving_block || !triangle) {
        std::cerr << "Could not create 2D meshes: " << renderer.GetLastError() << '\n';
        if (triangle) renderer.DestroyMesh(triangle);
        if (moving_block) renderer.DestroyMesh(moving_block);
        if (panel) renderer.DestroyMesh(panel);
        if (floor) renderer.DestroyMesh(floor);
        engine.Shutdown();
        return 1;
    }

    const auto floor_entity = engine.GetWorld().CreateEntity();
    auto& floor_transform = engine.GetWorld().AddTransform(floor_entity);
    floor_transform.SetLocalPosition({WindowWidth * 0.5f, 470.0f, 0.0f});
    engine.GetWorld().GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(
        floor_entity, Stratium::Graphics::MeshRender2D{floor, 0});
    const auto panel_entity = engine.GetWorld().CreateEntity();
    auto& panel_transform = engine.GetWorld().AddTransform(panel_entity);
    panel_transform.SetLocalPosition({WindowWidth * 0.5f, 270.0f, 0.0f});
    engine.GetWorld().GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(
        panel_entity, Stratium::Graphics::MeshRender2D{panel, 1});
    const auto triangle_entity = engine.GetWorld().CreateEntity();
    auto& triangle_transform = engine.GetWorld().AddTransform(triangle_entity);
    triangle_transform.SetLocalPosition({WindowWidth * 0.5f, 254.0f, 0.0f});
    engine.GetWorld().GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(
        triangle_entity, Stratium::Graphics::MeshRender2D{triangle, 2});
    const auto block_entity = engine.GetWorld().CreateEntity();
    auto& block_transform = engine.GetWorld().AddTransform(block_entity);
    block_transform.SetLocalPosition({220.0f, 392.0f, 0.0f});
    engine.GetWorld().GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(
        block_entity, Stratium::Graphics::MeshRender2D{moving_block, 3});

    Stratium::Graphics::OrthographicCamera camera;
    camera.right = static_cast<float>(WindowWidth);
    camera.bottom = static_cast<float>(WindowHeight);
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

        const float time = static_cast<float>(rendered_frames) * 0.025f;
        block_transform.SetLocalPosition({
            WindowWidth * 0.5f + std::sin(time) * 250.0f,
            392.0f + std::cos(time * 2.0f) * 24.0f,
            0.0f});
        triangle_transform.SetLocalRotation(glm::angleAxis(
            std::sin(time) * 0.2f,
            glm::vec3{0.0f, 0.0f, 1.0f}));
        if (!engine.GetWorld().UpdateTransforms()) {
            std::cerr << "Could not update 2D demo Transforms.\n";
            engine.Shutdown();
            return 1;
        }

        glm::mat4 view_projection{1.0f};
        if (!camera.BuildViewProjection(WindowWidth, WindowHeight, view_projection)) {
            std::cerr << "Could not build 2D camera projection.\n";
            engine.Shutdown();
            return 1;
        }
        const auto frame = engine.BeginFrame2D(
            view_projection,
            {0.0f, 0.0f, static_cast<float>(WindowWidth),
             static_cast<float>(WindowHeight)});
        if (frame == Stratium::Graphics::FrameResult::Skipped) {
            continue;
        }
        if (frame == Stratium::Graphics::FrameResult::Error) {
            std::cerr << "Could not begin frame: " << engine.GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }

        if (!engine.EndFrame()) {
            std::cerr << "Could not present frame: " << renderer.GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }
        ++rendered_frames;
    }

    std::cout << "Presented " << rendered_frames
              << " Vulkan frames through the 2D pipeline (RGBA, transforms, layering).\n";
    const bool resources_released =
        renderer.DestroyMesh(triangle) &&
        renderer.DestroyMesh(moving_block) &&
        renderer.DestroyMesh(panel) &&
        renderer.DestroyMesh(floor);
    if (!resources_released) {
        std::cerr << "Could not release 2D demo meshes: " << renderer.GetLastError() << '\n';
        engine.Shutdown();
        return 1;
    }
    engine.Shutdown();
    return 0;
}
