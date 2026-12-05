#include "StratiumEngine/Core/Core.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <charconv>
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

    std::array<Stratium::Graphics::Vertex3D, 36> MakeCube()
    {
        using Vertex = Stratium::Graphics::Vertex3D;
        const glm::vec3 front{0.95f, 0.30f, 0.24f};
        const glm::vec3 back{0.35f, 0.25f, 0.90f};
        const glm::vec3 left{0.20f, 0.75f, 0.55f};
        const glm::vec3 right{0.95f, 0.70f, 0.22f};
        const glm::vec3 top{0.30f, 0.62f, 0.98f};
        const glm::vec3 bottom{0.78f, 0.32f, 0.80f};

        return {{
            {{-0.5f, -0.5f,  0.5f}, front}, {{ 0.5f, -0.5f,  0.5f}, front},
            {{ 0.5f,  0.5f,  0.5f}, front}, {{-0.5f, -0.5f,  0.5f}, front},
            {{ 0.5f,  0.5f,  0.5f}, front}, {{-0.5f,  0.5f,  0.5f}, front},
            {{ 0.5f, -0.5f, -0.5f}, back}, {{-0.5f, -0.5f, -0.5f}, back},
            {{-0.5f,  0.5f, -0.5f}, back}, {{ 0.5f, -0.5f, -0.5f}, back},
            {{-0.5f,  0.5f, -0.5f}, back}, {{ 0.5f,  0.5f, -0.5f}, back},
            {{-0.5f, -0.5f, -0.5f}, left}, {{-0.5f, -0.5f,  0.5f}, left},
            {{-0.5f,  0.5f,  0.5f}, left}, {{-0.5f, -0.5f, -0.5f}, left},
            {{-0.5f,  0.5f,  0.5f}, left}, {{-0.5f,  0.5f, -0.5f}, left},
            {{ 0.5f, -0.5f,  0.5f}, right}, {{ 0.5f, -0.5f, -0.5f}, right},
            {{ 0.5f,  0.5f, -0.5f}, right}, {{ 0.5f, -0.5f,  0.5f}, right},
            {{ 0.5f,  0.5f, -0.5f}, right}, {{ 0.5f,  0.5f,  0.5f}, right},
            {{-0.5f,  0.5f,  0.5f}, top}, {{ 0.5f,  0.5f,  0.5f}, top},
            {{ 0.5f,  0.5f, -0.5f}, top}, {{-0.5f,  0.5f,  0.5f}, top},
            {{ 0.5f,  0.5f, -0.5f}, top}, {{-0.5f,  0.5f, -0.5f}, top},
            {{-0.5f, -0.5f, -0.5f}, bottom}, {{ 0.5f, -0.5f, -0.5f}, bottom},
            {{ 0.5f, -0.5f,  0.5f}, bottom}, {{-0.5f, -0.5f, -0.5f}, bottom},
            {{ 0.5f, -0.5f,  0.5f}, bottom}, {{-0.5f, -0.5f,  0.5f}, bottom}
        }};
    }

} // namespace

int main(int argc, char** argv)
{
    std::uint32_t frame_limit = 0;
    if (!ParseFrameLimit(argc, argv, frame_limit)) {
        std::cerr << "Usage: StratiumEngine.3D.Demo [--frames=<positive count>]\n";
        return 2;
    }

    Stratium::Engine engine;
    Stratium::Graphics::RendererConfig renderer_config;
    renderer_config.window_title = "Stratium Engine - Vulkan 3D Renderer";
    renderer_config.window_width = 960;
    renderer_config.window_height = 540;
    renderer_config.clear_color = {0.025f, 0.035f, 0.065f, 1.0f};
    if (!engine.Initialize(renderer_config)) {
        std::cerr << "Engine initialization failed: " << engine.GetLastError() << '\n';
        return 1;
    }

    const auto& driver = engine.GetRenderer().GetGPUDriverName();
    std::cout << "SDL_GPU driver: " << driver << '\n';
    if (driver != "vulkan") {
        std::cerr << "The 3D renderer validation requires SDL_GPU's Vulkan backend.\n";
        engine.Shutdown();
        return 1;
    }

    const auto cube_vertices = MakeCube();
    const auto cube = engine.GetRenderer().CreateMesh(cube_vertices);
    if (!cube) {
        std::cerr << "Could not create 3D cube mesh: "
                  << engine.GetRenderer().GetLastError() << '\n';
        engine.Shutdown();
        return 1;
    }

    const auto ecs_entity = engine.GetWorld().CreateEntity();
    engine.GetWorld().AddTransform(ecs_entity).SetLocalPosition({-0.72f, 0.48f, 0.0f});
    const Stratium::Graphics::Vertex3D ecs_triangle[] = {
        {{-0.18f, -0.18f, 0.55f}, {0.20f, 0.95f, 0.72f}},
        {{ 0.18f, -0.18f, 0.55f}, {0.20f, 0.95f, 0.72f}},
        {{ 0.00f,  0.18f, 0.55f}, {0.20f, 0.95f, 0.72f}}
    };
    const auto ecs_mesh = engine.GetRenderer().CreateMesh(ecs_triangle);
    if (!ecs_mesh) {
        std::cerr << "Could not create ECS validation mesh: "
                  << engine.GetRenderer().GetLastError() << '\n';
        engine.GetRenderer().DestroyMesh(cube);
        engine.Shutdown();
        return 1;
    }
    engine.GetWorld().GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
        ecs_entity,
        Stratium::Graphics::MeshRender{ecs_mesh, true});

    const glm::mat4 view = glm::lookAt(
        glm::vec3{3.4f, 2.8f, 4.8f},
        glm::vec3{0.0f, 0.0f, 0.0f},
        glm::vec3{0.0f, 1.0f, 0.0f});
    const glm::mat4 projection = glm::perspectiveRH_ZO(
        glm::radians(48.0f),
        960.0f / 540.0f,
        0.1f,
        100.0f);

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

        const auto frame = engine.BeginFrame(
            projection * view,
            Stratium::Graphics::Viewport{0.0f, 0.0f, 960.0f, 540.0f});
        if (frame == Stratium::Graphics::FrameResult::Skipped) {
            continue;
        }
        if (frame == Stratium::Graphics::FrameResult::Error) {
            std::cerr << "Could not begin frame: " << engine.GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }

        const float rotation = static_cast<float>(rendered_frames) * 0.02f;
        const glm::mat4 model = glm::rotate(
            glm::mat4{1.0f}, rotation, glm::vec3{0.35f, 1.0f, 0.2f});
        if (!engine.GetRenderer().DrawMesh(cube, projection * view * model)) {
            std::cerr << "3D mesh draw failed: "
                      << engine.GetRenderer().GetLastError() << '\n';
            engine.EndFrame();
            engine.Shutdown();
            return 1;
        }
        if (!engine.GetRenderer().RenderOverlay(
                [](SDL_GPUCommandBuffer* command_buffer, SDL_GPURenderPass* render_pass) {
                    return command_buffer != nullptr && render_pass != nullptr;
                })) {
            std::cerr << "Could not invoke overlay render hook: "
                      << engine.GetRenderer().GetLastError() << '\n';
            engine.EndFrame();
            engine.Shutdown();
            return 1;
        }
        if (!engine.EndFrame()) {
            std::cerr << "Could not present frame: "
                      << engine.GetRenderer().GetLastError() << '\n';
            engine.Shutdown();
            return 1;
        }
        ++rendered_frames;
    }

    std::cout << "Presented " << rendered_frames
              << " Vulkan frames with perspective 3D and ECS MeshRender.\n";
    const bool resources_released =
        engine.GetRenderer().DestroyMesh(ecs_mesh) &&
        engine.GetRenderer().DestroyMesh(cube);
    if (!resources_released) {
        std::cerr << "Could not release demo meshes: "
                  << engine.GetRenderer().GetLastError() << '\n';
        engine.Shutdown();
        return 1;
    }
    engine.Shutdown();
    return 0;
}
