#include "StratiumEngine/Core/Engine.hpp"
#include "StratiumEngine/Editor/Editor.hpp"

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"

#include <SDL3/SDL.h>

#include <charconv>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

namespace {

    constexpr char EditorWindowTitle[] = "Stratium Engine Editor";

    bool ParseFrameLimit(int argc, char** argv, std::uint32_t& frame_limit)
    {
        if (argc == 1) {
            return true;
        }
        constexpr std::string_view prefix = "--frames=";
        if (argc != 2 || !std::string_view{argv[1]}.starts_with(prefix)) {
            return false;
        }
        const auto value = std::string_view{argv[1]}.substr(prefix.size());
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
        std::cerr << "Usage: StratiumEngine.Editor [--frames=<positive count>]\n";
        return 2;
    }

    Stratium::Engine engine;
    Stratium::Graphics::RendererConfig renderer_config;
    renderer_config.window_title = EditorWindowTitle;
    renderer_config.window_width = 1600;
    renderer_config.window_height = 900;
    renderer_config.clear_color = {0.075f, 0.085f, 0.105f, 1.0f};
    if (!engine.Initialize(renderer_config)) {
        std::cerr << "Editor engine initialization failed: "
                  << engine.GetLastError() << '\n';
        return 1;
    }
    if (engine.GetRenderer().GetGPUDriverName() != "vulkan") {
        std::cerr << "The editor currently requires SDL_GPU Vulkan.\n";
        engine.Shutdown();
        return 1;
    }

    const char* base_path = SDL_GetBasePath();
    if (!base_path) {
        std::cerr << "Could not locate the editor executable directory: "
                  << SDL_GetError() << '\n';
        engine.Shutdown();
        return 1;
    }
    const std::string icon_path = std::string{base_path} + "StratiumIcon.png";
    SDL_Surface* editor_icon = SDL_LoadPNG(icon_path.c_str());
    if (!editor_icon) {
        std::cerr << "Could not load the editor PNG icon: "
                  << SDL_GetError() << '\n';
        engine.Shutdown();
        return 1;
    }
    const bool icon_set =
        SDL_SetWindowIcon(engine.GetRenderer().GetNativeWindow(), editor_icon);
    SDL_DestroySurface(editor_icon);
    if (!icon_set) {
        std::cerr << "Could not set the editor window icon: "
                  << SDL_GetError() << '\n';
        engine.Shutdown();
        return 1;
    }

    char* preference_path = SDL_GetPrefPath("SynthesisLab", "StratiumEngine");
    if (!preference_path) {
        std::cerr << "Could not locate the editor preferences directory: "
                  << SDL_GetError() << '\n';
        engine.Shutdown();
        return 1;
    }
    const std::filesystem::path preferences_directory{preference_path};
    SDL_free(preference_path);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard |
                      ImGuiConfigFlags_DockingEnable;
    io.ConfigDpiScaleFonts = true;
    const auto layout_path = preferences_directory / "layout.ini";
    const std::string layout_path_string = layout_path.string();
    io.IniFilename = layout_path_string.c_str();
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

    Stratium::Editor::Editor editor{engine, preferences_directory};
    if (!engine.SetPaused(true)) {
        std::cerr << "Could not pause simulation for scene editing: "
                  << engine.GetLastError() << '\n';
        editor.Shutdown();
        ShutdownImGui(true, true);
        engine.Shutdown();
        return 1;
    }
    if (!editor.Initialize()) {
        std::cerr << editor.GetLastError() << '\n';
        editor.Shutdown();
        ShutdownImGui(true, true);
        engine.Shutdown();
        return 1;
    }

    bool running = true;
    std::uint32_t rendered_frames = 0;
    Stratium::TickCallbacks tick_callbacks;
    tick_callbacks.fixed_update =
        [&editor](Stratium::World&, float delta_seconds) {
            editor.FixedUpdateScripts(delta_seconds);
        };
    tick_callbacks.update =
        [&editor](Stratium::World&, float delta_seconds) {
            editor.UpdateScripts(delta_seconds);
        };
    while (running && !engine.IsQuitRequested() &&
           (frame_limit == 0 || rendered_frames < frame_limit)) {
        if (!engine.PollEvents([](const SDL_Event& event) {
                ImGui_ImplSDL3_ProcessEvent(&event);
            })) {
            std::cerr << "Could not process window events.\n";
            running = false;
            break;
        }
        if (engine.IsQuitRequested()) {
            break;
        }
        if (!engine.Tick(tick_callbacks)) {
            std::cerr << "Engine tick failed: " << engine.GetLastError() << '\n';
            running = false;
            break;
        }
        editor.ProcessPendingResources();

        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        editor.Draw();
        ImGui::Render();
        ImDrawData* draw_data = ImGui::GetDrawData();
        const auto& scene_viewport = editor.GetSceneViewport();
        const auto prepare_draw_data = [draw_data](SDL_GPUCommandBuffer* command_buffer) {
            ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, command_buffer);
            return true;
        };
        Stratium::Graphics::FrameResult frame;
        if (scene_viewport.width > 0.0f && scene_viewport.height > 0.0f) {
            frame = editor.BeginSceneFrame(prepare_draw_data);
        } else {
            frame = engine.GetRenderer().BeginFrame(prepare_draw_data);
        }
        if (frame == Stratium::Graphics::FrameResult::Skipped) {
            continue;
        }
        if (frame == Stratium::Graphics::FrameResult::Error) {
            const auto& renderer_error = engine.GetRenderer().GetLastError();
            std::cerr << "Could not begin editor frame: "
                      << (engine.GetLastError().empty()
                              ? renderer_error
                              : engine.GetLastError())
                      << '\n';
            running = false;
            break;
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
            running = false;
            break;
        }
        ++rendered_frames;
    }

    editor.Shutdown();
    ShutdownImGui(true, true);
    engine.Shutdown();
    return running ? 0 : 1;
}
