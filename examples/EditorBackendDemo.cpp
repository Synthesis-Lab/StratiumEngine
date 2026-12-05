#include "StratiumEngine/Core/Core.hpp"

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"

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
        const auto result =
            std::from_chars(value.data(), value.data() + value.size(), frame_limit);
        return result.ec == std::errc{} && result.ptr == value.data() + value.size() &&
               frame_limit > 0;
    }

    void ShutdownImGui(bool renderer_initialized, bool platform_initialized)
    {
        if (renderer_initialized) {
            ImGui_ImplSDLGPU3_Shutdown();
        }
        if (platform_initialized) {
            ImGui_ImplSDL3_Shutdown();
        }
        ImGui::DestroyContext();
    }

} // namespace

int main(int argc, char** argv)
{
    std::uint32_t frame_limit = 0;
    if (!ParseFrameLimit(argc, argv, frame_limit)) {
        std::cerr << "Usage: StratiumEngine.Editor.Backend.Demo "
                     "[--frames=<positive count>]\n";
        return 2;
    }

    Stratium::Engine engine;
    Stratium::Graphics::RendererConfig renderer_config;
    renderer_config.window_title = "Stratium Engine - Dear ImGui backend check";
    if (!engine.Initialize(renderer_config)) {
        std::cerr << "Engine initialization failed: " << engine.GetLastError() << '\n';
        return 1;
    }
    if (engine.GetRenderer().GetGPUDriverName() != "vulkan") {
        std::cerr << "Dear ImGui backend demo requires SDL_GPU Vulkan.\n";
        engine.Shutdown();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    if (!ImGui_ImplSDL3_InitForSDLGPU(engine.GetRenderer().GetNativeWindow())) {
        std::cerr << "Could not initialize Dear ImGui SDL3 backend.\n";
        ShutdownImGui(false, false);
        engine.Shutdown();
        return 1;
    }

    ImGui_ImplSDLGPU3_InitInfo renderer_info{};
    renderer_info.Device = engine.GetRenderer().GetNativeDevice();
    renderer_info.ColorTargetFormat = engine.GetRenderer().GetSwapchainFormat();
    if (!ImGui_ImplSDLGPU3_Init(&renderer_info)) {
        std::cerr << "Could not initialize Dear ImGui SDL_GPU backend.\n";
        ShutdownImGui(false, true);
        engine.Shutdown();
        return 1;
    }

    std::uint32_t rendered_frames = 0;
    while (!engine.IsQuitRequested() &&
           (frame_limit == 0 || rendered_frames < frame_limit)) {
        if (!engine.PollEvents([](const SDL_Event& event) {
                ImGui_ImplSDL3_ProcessEvent(&event);
            })) {
            std::cerr << "Could not process window events.\n";
            ShutdownImGui(true, true);
            engine.Shutdown();
            return 1;
        }
        if (engine.IsQuitRequested()) {
            break;
        }
        if (!engine.Tick()) {
            std::cerr << "Engine tick failed: " << engine.GetLastError() << '\n';
            ShutdownImGui(true, true);
            engine.Shutdown();
            return 1;
        }

        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImGui::Begin("Stratium Editor Backend");
        ImGui::TextUnformatted("Dear ImGui is rendering through SDL3 + SDL_GPU/Vulkan.");
        ImGui::Text("Frame: %u", rendered_frames);
        ImGui::End();
        ImGui::Render();
        ImDrawData* draw_data = ImGui::GetDrawData();

        std::uint32_t drawable_width = 0;
        std::uint32_t drawable_height = 0;
        if (!engine.GetRenderer().GetDrawableSize(drawable_width, drawable_height)) {
            std::cerr << "Could not query the drawable size.\n";
            ShutdownImGui(true, true);
            engine.Shutdown();
            return 1;
        }
        const Stratium::Graphics::Viewport viewport{
            0.0f,
            0.0f,
            static_cast<float>(drawable_width),
            static_cast<float>(drawable_height)};
        const auto frame = engine.BeginFrame2D(
            glm::mat4{1.0f},
            viewport,
            [draw_data](SDL_GPUCommandBuffer* command_buffer) {
                ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, command_buffer);
                return true;
            });
        if (frame == Stratium::Graphics::FrameResult::Skipped) {
            continue;
        }
        if (frame == Stratium::Graphics::FrameResult::Error) {
            std::cerr << "Could not begin editor UI frame: "
                      << engine.GetLastError() << '\n';
            ShutdownImGui(true, true);
            engine.Shutdown();
            return 1;
        }
        if (!engine.GetRenderer().RenderOverlay(
                [draw_data](SDL_GPUCommandBuffer* command_buffer,
                            SDL_GPURenderPass* render_pass) {
                    ImGui_ImplSDLGPU3_RenderDrawData(
                        draw_data, command_buffer, render_pass);
                    return true;
                }) ||
            !engine.EndFrame()) {
            std::cerr << "Could not render editor UI: "
                      << engine.GetRenderer().GetLastError() << '\n';
            ShutdownImGui(true, true);
            engine.Shutdown();
            return 1;
        }
        ++rendered_frames;
    }

    std::cout << "Rendered " << rendered_frames
              << " Dear ImGui frames through SDL_GPU/Vulkan.\n";
    ShutdownImGui(true, true);
    engine.Shutdown();
    return 0;
}
