#include "StratiumEngine/Core/Engine.hpp"
#include "StratiumEngine/Editor/Editor.hpp"
#include "EditorConfig.hpp"
#include "EditorPalette.hpp"
#include "EditorStartup.hpp"
#include "ProjectLibrary.hpp"

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"

#include <SDL3/SDL.h>

#include <charconv>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

    constexpr char EditorWindowTitle[] = "Stratium Engine";

    struct hub_state {
        std::array<char, 2048> create_parent{};
        std::array<char, 160> create_name{};
        std::array<char, 2048> import_path{};
        std::array<char, 2048> scan_path{};
        std::array<char, 2048> search{};
        std::array<char, 160> rename{};
        std::filesystem::path rename_project;
        std::filesystem::path selected_path;
        std::optional<Stratium::Editor::Detail::project_entry> pending_project;
        std::optional<Stratium::Editor::Detail::project_entry> loading_project;
        Stratium::Editor::Detail::EditorPreferences preferences;
        std::string status;
        std::string preference_error;
        float rendered_ui_scale = 1.0f;
        int sort_mode = 0;
        bool picker_completed = false;
        int picker_target = 0;
    };

    std::filesystem::path path_from_utf8(std::string_view value);

    void SDLCALL folder_picker_callback(
        void* userdata, const char* const* filelist, int)
    {
        auto* state = static_cast<hub_state*>(userdata);
        state->picker_completed = true;
        if (filelist && filelist[0]) {
            state->selected_path = path_from_utf8(filelist[0]);
        } else {
            state->selected_path.clear();
        }
    }

    void choose_folder(hub_state& state, SDL_Window* window, int target)
    {
        state.picker_target = target;
        state.picker_completed = false;
        state.selected_path.clear();
        SDL_ShowOpenFolderDialog(
            folder_picker_callback, &state, window, nullptr, false);
    }

    std::string lower_ascii(std::string value)
    {
        std::transform(
            value.begin(), value.end(), value.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        return value;
    }

    std::string path_to_utf8(const std::filesystem::path& path)
    {
        const auto utf8 = path.u8string();
        return {
            reinterpret_cast<const char*>(utf8.data()), utf8.size()};
    }

    std::filesystem::path path_from_utf8(std::string_view value)
    {
        std::u8string utf8;
        utf8.reserve(value.size());
        for (const char byte : value) {
            utf8.push_back(static_cast<char8_t>(
                static_cast<unsigned char>(byte)));
        }
        return std::filesystem::path{utf8};
    }

    void apply_hub_appearance(const hub_state& state)
    {
        Stratium::Editor::Detail::apply_editor_theme(
            state.preferences.theme == "light", state.rendered_ui_scale);
    }

    void update_hub_ui_scale(hub_state& state)
    {
        const float target = state.preferences.ui_scale;
        const float difference = target - state.rendered_ui_scale;
        if (std::abs(difference) <= 0.001f) {
            if (state.rendered_ui_scale != target) {
                state.rendered_ui_scale = target;
                apply_hub_appearance(state);
            }
            return;
        }
        const float blend =
            1.0f - std::exp(-12.0f * ImGui::GetIO().DeltaTime);
        state.rendered_ui_scale += difference * blend;
        apply_hub_appearance(state);
    }

    void save_hub_preferences(
        hub_state& state, const std::filesystem::path& preferences_directory)
    {
        std::string error;
        if (!Stratium::Editor::Detail::SaveEditorPreferences(
                preferences_directory,
                state.preferences, error)) {
            state.preference_error = std::move(error);
        } else {
            state.preference_error.clear();
        }
    }

    bool open_project(
        const Stratium::Editor::Detail::project_entry& project,
        Stratium::Editor::Detail::project_library& library,
        Stratium::Engine& engine,
        const std::filesystem::path& preferences_directory,
        std::unique_ptr<Stratium::Editor::Editor>& editor,
        hub_state& state,
        Stratium::Editor::Detail::startup_view& active_view,
        ImFont* mono_editor_font)
    {
        std::string error;
        if (!library.mark_opened(project.path, error)) {
            state.status = "Could not update project history: " + error;
        }
        auto candidate = std::make_unique<Stratium::Editor::Editor>(
            engine, preferences_directory, project.path, project.display_name,
            mono_editor_font);
        if (!candidate->Initialize()) {
            state.status = "Could not open project: " + candidate->GetLastError();
            candidate->Shutdown();
            return false;
        }
        editor = std::move(candidate);
        active_view = Stratium::Editor::Detail::startup_view::workspace;
        state.status.clear();
        return true;
    }

    void draw_loading_screen(
        const hub_state& state, SDL_GPUTexture* branding_texture,
        std::uint32_t branding_width, std::uint32_t branding_height)
    {
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin(
            "Loading Project", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoBringToFrontOnFocus);
        const float scale = state.rendered_ui_scale;
        const float logo_width = std::min(
            520.0f * scale, viewport->WorkSize.x * 0.42f);
        const float logo_height =
            branding_width != 0
                ? logo_width * static_cast<float>(branding_height) /
                      static_cast<float>(branding_width)
                : 0.0f;
        const ImVec2 center{
            viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
            viewport->WorkPos.y + viewport->WorkSize.y * 0.5f};
        if (branding_texture && logo_height > 0.0f) {
            ImGui::SetCursorScreenPos({
                center.x - logo_width * 0.5f,
                center.y - logo_height - 24.0f * scale});
            ImGui::Image(
                static_cast<ImTextureID>(
                    reinterpret_cast<intptr_t>(branding_texture)),
                {logo_width, logo_height});
        }
        const char* title = state.loading_project
            ? state.loading_project->display_name.c_str()
            : "project";
        const std::string loading_text =
            "Loading " + std::string{title} + "...";
        const float text_width =
            ImGui::CalcTextSize(loading_text.c_str()).x;
        ImGui::SetCursorScreenPos({
            center.x - text_width * 0.5f, center.y + 12.0f * scale});
        ImGui::TextUnformatted(loading_text.c_str());
        const float progress_width = std::min(
            420.0f * scale, viewport->WorkSize.x * 0.35f);
        ImGui::SetCursorScreenPos({
            center.x - progress_width * 0.5f, center.y + 44.0f * scale});
        ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), {progress_width, 0});
        ImGui::End();
    }

    void request_project_open(
        hub_state& state,
        const Stratium::Editor::Detail::project_entry& project)
    {
        state.pending_project = project;
    }

    void draw_project_hub(
        Stratium::Editor::Detail::project_library& library,
        hub_state& state, SDL_Window* window, Stratium::Engine& engine,
        const std::filesystem::path& preferences_directory,
        std::unique_ptr<Stratium::Editor::Editor>& editor,
        Stratium::Editor::Detail::startup_view& active_view,
        ImFont* mono_editor_font, SDL_GPUTexture* branding_texture,
        std::uint32_t branding_width, std::uint32_t branding_height)
    {
        const auto* viewport = ImGui::GetMainViewport();
        update_hub_ui_scale(state);
        const float scale = state.rendered_ui_scale;
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin(
            "Project Hub", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoBringToFrontOnFocus);
        constexpr float HorizontalPadding = 34.0f;
        ImGui::SetCursorPos({HorizontalPadding * scale, 24.0f * scale});
        float logo_height = 0.0f;
        if (branding_texture && branding_width != 0 &&
            branding_height != 0) {
            const float width = std::min(
                300.0f * scale,
                ImGui::GetContentRegionAvail().x * 0.42f);
            logo_height = width * static_cast<float>(branding_height) /
                          static_cast<float>(branding_width);
            ImGui::Image(
                static_cast<ImTextureID>(
                    reinterpret_cast<intptr_t>(branding_texture)),
                {width, logo_height});
        } else {
            ImGui::TextUnformatted("STRATIUM ENGINE");
        }
        float header_height =
            24.0f * scale + logo_height + 14.0f * scale;
        ImGui::SetCursorPos({HorizontalPadding * scale, header_height});
        ImGui::TextUnformatted("Your projects");
        header_height += 24.0f * scale;
        ImGui::SetCursorPos({HorizontalPadding * scale, header_height});
        ImGui::TextDisabled("Create something new or continue where you left off.");
        header_height += 32.0f * scale;
        ImGui::SetCursorPos({HorizontalPadding * scale, header_height});
        const float available_width = ImGui::GetContentRegionAvail().x;
        const bool stacked_layout = available_width < 820.0f * scale;
        const float actions_width =
            std::min(320.0f * scale, std::max(240.0f * scale, available_width * 0.30f));
        ImGui::BeginChild(
            "HubActions",
            {stacked_layout ? 0.0f : actions_width,
             stacked_layout ? 300.0f * scale : 0.0f},
            ImGuiChildFlags_Borders);
        ImGui::TextUnformatted("GET STARTED");
        ImGui::Separator();
        ImGui::TextDisabled("Project name");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText(
            "##project_name", state.create_name.data(), state.create_name.size());
        ImGui::TextDisabled("Location");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText(
            "##project_location", state.create_parent.data(),
            state.create_parent.size());
        if (ImGui::Button("Choose location...", {-1.0f, 32.0f * scale})) {
            choose_folder(state, window, 1);
        }
        const bool can_create = state.create_name[0] != '\0' &&
                                state.create_parent[0] != '\0';
        ImGui::BeginDisabled(!can_create);
        if (ImGui::Button("\ue0d5  Create project", {-1.0f, 36.0f * scale})) {
            Stratium::Editor::Detail::project_entry project;
            std::string error;
            if (library.create(
                    path_from_utf8(state.create_parent.data()),
                    state.create_name.data(),
                    project, error)) {
                request_project_open(state, project);
            } else {
                state.status = "Could not create project: " + error;
            }
        }
        ImGui::EndDisabled();
        ImGui::Spacing();
        ImGui::TextUnformatted("IMPORT");
        ImGui::Separator();
        ImGui::TextDisabled("Project folder");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText(
            "##import_project_folder", state.import_path.data(),
            state.import_path.size());
        if (ImGui::Button("Choose project...", {-1.0f, 32.0f * scale})) {
            choose_folder(state, window, 2);
        }
        if (ImGui::Button("\ue23e  Import project", {-1.0f, 36.0f * scale})) {
            std::string error;
            Stratium::Editor::Detail::project_entry project;
            const auto path = path_from_utf8(state.import_path.data());
            if (library.import_project(
                    path, path_to_utf8(path.filename()), project, error)) {
                state.status = "Project added to your library.";
            } else {
                state.status = "Could not import project: " + error;
            }
        }
        ImGui::Spacing();
        ImGui::TextUnformatted("SCAN A FOLDER");
        ImGui::Separator();
        ImGui::TextDisabled("Folder to scan");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText(
            "##folder_to_scan", state.scan_path.data(), state.scan_path.size());
        if (ImGui::Button("Choose folder...", {-1.0f, 32.0f * scale})) {
            choose_folder(state, window, 3);
        }
        if (ImGui::Button("\ue53b  Scan selected folder", {-1.0f, 36.0f * scale})) {
            std::size_t count = 0;
            std::string error;
            if (library.scan_folder(
                    path_from_utf8(state.scan_path.data()), count, error)) {
                state.status = "Added " + std::to_string(count) +
                               " project(s). Only this folder and its direct "
                               "subfolders were checked.";
            } else {
                state.status = "Folder scan failed: " + error;
            }
        }
        ImGui::Spacing();
        ImGui::TextUnformatted("APPEARANCE");
        ImGui::Separator();
        const char* theme = state.preferences.theme == "light"
                                ? "Stratium Light"
                                : "Stratium Dark";
        ImGui::TextDisabled("Theme");
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##theme", theme)) {
            for (const auto* option : {"Stratium Dark", "Stratium Light"}) {
                const std::string value =
                    std::string{option} == "Stratium Light" ? "light" : "dark";
                if (ImGui::Selectable(option, state.preferences.theme == value)) {
                    state.preferences.theme = value;
                    apply_hub_appearance(state);
                    save_hub_preferences(state, preferences_directory);
                }
            }
            ImGui::EndCombo();
        }
        int scale_percentage =
            static_cast<int>(state.preferences.ui_scale * 100.0f + 0.5f);
        ImGui::TextDisabled("UI scale");
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::SliderInt(
                "##ui_scale", &scale_percentage, 75, 150, "%d%%")) {
            state.preferences.ui_scale =
                static_cast<float>(scale_percentage) / 100.0f;
            apply_hub_appearance(state);
            save_hub_preferences(state, preferences_directory);
        }
        ImGui::EndChild();

        if (!stacked_layout) {
            ImGui::SameLine(0.0f, 12.0f * scale);
        }
        ImGui::BeginChild("HubProjectList", {0.0f, 0.0f});
        const float list_width = ImGui::GetContentRegionAvail().x;
        const bool compact_cards = list_width < 440.0f * scale;
        const char* sort_options[] = {"Name", "Recently opened", "Favorites first"};
        if (list_width < 560.0f * scale) {
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint(
                "##project_search", "Search projects...", state.search.data(),
                state.search.size());
            ImGui::TextDisabled("Sort projects");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::Combo("##project_sort", &state.sort_mode, sort_options, 3);
        } else {
            const float sort_width =
                std::min(190.0f * scale, list_width * 0.34f);
            const float search_width =
                std::max(1.0f, list_width - sort_width - 8.0f * scale);
            ImGui::SetNextItemWidth(search_width);
            ImGui::InputTextWithHint(
                "##project_search", "Search projects...", state.search.data(),
                state.search.size());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(sort_width);
            ImGui::Combo("##project_sort", &state.sort_mode, sort_options, 3);
        }
        ImGui::Separator();
        auto projects = library.projects();
        std::sort(
            projects.begin(), projects.end(),
            [&state](const auto& left, const auto& right) {
                if (state.sort_mode == 1) {
                    if (left.last_opened != right.last_opened) {
                        return left.last_opened > right.last_opened;
                    }
                } else if (state.sort_mode == 2 &&
                           left.favorite != right.favorite) {
                    return left.favorite;
                }
                return lower_ascii(left.display_name) <
                       lower_ascii(right.display_name);
            });
        const auto query = lower_ascii(state.search.data());
        std::size_t shown = 0;
        for (const auto& project : projects) {
            if (!query.empty() &&
                lower_ascii(project.display_name).find(query) == std::string::npos &&
                lower_ascii(path_to_utf8(project.path)).find(query) ==
                    std::string::npos) {
                continue;
            }
            ImGui::PushID(project.path.string().c_str());
            ImGui::BeginChild(
                "ProjectCard",
                {0.0f, (compact_cards ? 148.0f : 112.0f) * scale},
                ImGuiChildFlags_Borders);
            ImGui::SetCursorPos({16.0f * scale, 12.0f * scale});
            ImGui::TextUnformatted(project.display_name.c_str());
            const float favorite_width = 34.0f * scale;
            ImGui::SetCursorPos({
                ImGui::GetContentRegionAvail().x - favorite_width,
                10.0f * scale});
            const char* favorite_icon =
                project.favorite ? "★" : "☆";
            if (ImGui::Button(
                    favorite_icon, {favorite_width, 28.0f * scale})) {
                std::string error;
                if (!library.set_favorite(
                        project.path, !project.favorite, error)) {
                    state.status = "Could not update favorite: " + error;
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(
                    project.favorite
                        ? "Remove from favorites"
                        : "Add to favorites");
            }
            ImGui::SetCursorPos({16.0f * scale, 40.0f * scale});
            const auto project_path = path_to_utf8(project.path);
            ImGui::TextDisabled("%s", project_path.c_str());
            ImGui::SetCursorPos({16.0f * scale, 68.0f * scale});
            const float button_row_width =
                ImGui::GetContentRegionAvail().x - 16.0f * scale;
            const float button_spacing = ImGui::GetStyle().ItemSpacing.x;
            const bool compact_buttons =
                compact_cards ||
                button_row_width < 350.0f * scale + button_spacing * 2.0f;
            const float open_width = compact_buttons
                ? (button_row_width - button_spacing) * 0.5f
                : 88.0f * scale;
            const float rename_width = compact_buttons
                ? open_width
                : 88.0f * scale;
            if (ImGui::Button("Open", {open_width, 28.0f * scale})) {
                request_project_open(state, project);
            }
            ImGui::SameLine();
            if (ImGui::Button("Rename", {rename_width, 28.0f * scale})) {
                state.rename_project = project.path;
                std::snprintf(
                    state.rename.data(), state.rename.size(), "%s",
                    project.display_name.c_str());
                ImGui::OpenPopup("Edit project name");
            }
            ImGui::SameLine();
            if (compact_buttons) {
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4.0f * scale);
                ImGui::SetCursorPosX(16.0f * scale);
            }
            const float remove_width = compact_buttons
                ? button_row_width
                : 150.0f * scale;
            if (ImGui::Button(
                    "Remove from list", {remove_width, 28.0f * scale})) {
                std::string error;
                if (!library.remove_project(project.path, error)) {
                    state.status = "Could not remove project: " + error;
                } else {
                    state.status =
                        "Removed from the library. Project files were not deleted.";
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Only removes this library entry.");
            }
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
                ImGui::IsWindowHovered() && ImGui::IsWindowFocused()) {
                request_project_open(state, project);
            }
            ImGui::EndChild();
            ImGui::PopID();
            ++shown;
        }
        if (shown == 0) {
            ImGui::Spacing();
            ImGui::TextDisabled(
                query.empty()
                    ? "No projects yet. Create one or import an existing project."
                    : "No projects match your search.");
        }
        if (ImGui::BeginPopupModal(
                "Edit project name", nullptr,
                ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Change the display name for this project.");
            ImGui::InputText(
                "Display name", state.rename.data(), state.rename.size());
            if (ImGui::Button("Save")) {
                std::string error;
                if (library.rename_project(
                        state.rename_project, state.rename.data(), error)) {
                    state.status = "Project display name updated.";
                    ImGui::CloseCurrentPopup();
                } else {
                    state.status = "Could not rename project: " + error;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::EndChild();
        if (!state.status.empty()) {
            ImGui::SetCursorPos({340.0f, viewport->WorkSize.y - 36.0f});
            ImGui::TextWrapped("%s", state.status.c_str());
        }
        if (!state.preference_error.empty()) {
            ImGui::SetCursorPos({340.0f, viewport->WorkSize.y - 70.0f});
            ImGui::TextWrapped(
                "Preference save failed: %s", state.preference_error.c_str());
        }
        ImGui::End();

        if (state.picker_completed && !state.selected_path.empty()) {
            auto& target = state.picker_target == 1
                               ? state.create_parent
                               : state.picker_target == 2
                                     ? state.import_path
                                     : state.scan_path;
            std::snprintf(
                target.data(), target.size(), "%s",
                path_to_utf8(state.selected_path).c_str());
            state.picker_completed = false;
            state.selected_path.clear();
        }
    }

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
    std::error_code preference_directory_error;
    std::filesystem::create_directories(
        preferences_directory, preference_directory_error);
    if (preference_directory_error) {
        std::cerr << "Could not create editor preferences directory: "
                  << preference_directory_error.message() << '\n';
        engine.Shutdown();
        return 1;
    }

    hub_state hub_state;
    std::string preference_error;
    if (!Stratium::Editor::Detail::LoadEditorPreferences(
            preferences_directory, hub_state.preferences, preference_error)) {
        hub_state.preference_error =
            "Could not load preferences; using defaults: " + preference_error;
        hub_state.preferences = {};
    }
    hub_state.rendered_ui_scale = hub_state.preferences.ui_scale;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard |
                      ImGuiConfigFlags_DockingEnable;
    io.ConfigDpiScaleFonts = true;
    const std::filesystem::path font_directory{base_path};
    const auto interface_font_path =
        font_directory / "Inter-Regular.ttf";
    const auto mono_font_path =
        font_directory / "JetBrainsMono-Regular.ttf";
    const auto lucide_font_path = font_directory / "Lucide.ttf";
    ImFont* interface_font = io.Fonts->AddFontFromFileTTF(
        interface_font_path.string().c_str(), 16.0f);
    ImFontConfig lucide_config;
    lucide_config.MergeMode = true;
    lucide_config.PixelSnapH = true;
    constexpr ImWchar lucide_glyph_range[] = {0xE000, 0xE6FF, 0};
    const auto lucide_path_string = lucide_font_path.string();
    const bool lucide_font_loaded = io.Fonts->AddFontFromFileTTF(
        lucide_path_string.c_str(), 16.0f, &lucide_config,
        lucide_glyph_range) != nullptr;
    ImFont* mono_editor_font = io.Fonts->AddFontFromFileTTF(
        mono_font_path.string().c_str(), 15.0f);
    if (!interface_font || !mono_editor_font || !lucide_font_loaded) {
        std::cerr << "Could not load required bundled UI fonts from '"
                  << font_directory.string() << "'.\n";
        ShutdownImGui(false, false);
        engine.Shutdown();
        return 1;
    }
    io.FontDefault = interface_font;
    apply_hub_appearance(hub_state);
    const auto layout_path = preferences_directory / "layout-v5.ini";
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

    const std::filesystem::path branding_path =
        std::filesystem::path{base_path} / "StratiumReadme.png";
    size_t branding_file_size = 0;
    void* branding_file_data =
        SDL_LoadFile(branding_path.string().c_str(), &branding_file_size);
    if (!branding_file_data || branding_file_size == 0) {
        std::cerr << "Could not load editor branding image '"
                  << branding_path.string() << "': " << SDL_GetError() << '\n';
        SDL_free(branding_file_data);
        ShutdownImGui(true, true);
        engine.Shutdown();
        return 1;
    }
    const auto branding_texture =
        engine.GetRenderer().CreateTextureFromPNG(
            {static_cast<const std::byte*>(branding_file_data),
             branding_file_size},
            true);
    SDL_free(branding_file_data);
    std::uint32_t branding_width = 0;
    std::uint32_t branding_height = 0;
    if (!branding_texture ||
        !engine.GetRenderer().GetTextureDimensions(
            branding_texture, branding_width, branding_height)) {
        std::cerr << "Could not upload editor branding image: "
                  << engine.GetRenderer().GetLastError() << '\n';
        ShutdownImGui(true, true);
        engine.Shutdown();
        return 1;
    }

    if (!engine.SetPaused(true)) {
        std::cerr << "Could not pause simulation in the project hub: "
                  << engine.GetLastError() << '\n';
        ShutdownImGui(true, true);
        engine.Shutdown();
        return 1;
    }

    Stratium::Editor::Detail::project_library project_library{
        preferences_directory / "projects.json"};
    std::string library_error;
    if (!project_library.load(library_error)) {
        hub_state.status =
            "Could not load project library: " + library_error;
    }
    std::unique_ptr<Stratium::Editor::Editor> editor;
    auto active_view =
        Stratium::Editor::Detail::initial_startup_view();

    bool running = true;
    std::uint32_t rendered_frames = 0;
    Stratium::TickCallbacks tick_callbacks;
    tick_callbacks.fixed_update =
        [&editor](Stratium::World&, float delta_seconds) {
            if (editor) {
                editor->FixedUpdateScripts(delta_seconds);
            }
        };
    tick_callbacks.update =
        [&editor](Stratium::World&, float delta_seconds) {
            if (editor) {
                editor->UpdateScripts(delta_seconds);
            }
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
        if (!hub_state.loading_project && active_view ==
                Stratium::Editor::Detail::startup_view::workspace &&
            editor) {
            editor->ProcessPendingResources();
        }

        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        if (hub_state.loading_project) {
            SDL_SetWindowTitle(
                engine.GetRenderer().GetNativeWindow(),
                "Loading - Stratium Engine");
            draw_loading_screen(
                hub_state,
                engine.GetRenderer().GetNativeTexture(branding_texture),
                branding_width, branding_height);
        } else if (active_view ==
                Stratium::Editor::Detail::startup_view::workspace &&
            editor) {
            editor->Draw();
            const auto title =
                Stratium::Editor::Detail::project_window_title(
                    editor->get_project_display_name(), editor->get_scene_path());
            SDL_SetWindowTitle(
                engine.GetRenderer().GetNativeWindow(), title.c_str());
        } else {
            SDL_SetWindowTitle(
                engine.GetRenderer().GetNativeWindow(), EditorWindowTitle);
            draw_project_hub(
                project_library, hub_state,
                engine.GetRenderer().GetNativeWindow(), engine,
                preferences_directory, editor, active_view,
                mono_editor_font,
                engine.GetRenderer().GetNativeTexture(branding_texture),
                branding_width, branding_height);
        }
        ImGui::Render();
        if (hub_state.loading_project) {
            const auto project = std::move(*hub_state.loading_project);
            hub_state.loading_project.reset();
            open_project(
                project, project_library, engine, preferences_directory,
                editor, hub_state, active_view, mono_editor_font);
        } else if (hub_state.pending_project) {
            const auto project = std::move(*hub_state.pending_project);
            hub_state.pending_project.reset();
            hub_state.loading_project = project;
        }
        ImDrawData* draw_data = ImGui::GetDrawData();
        const auto scene_viewport = editor
            ? editor->GetSceneViewport()
            : Stratium::Graphics::Viewport{};
        const auto prepare_draw_data = [draw_data](SDL_GPUCommandBuffer* command_buffer) {
            ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, command_buffer);
            return true;
        };
        Stratium::Graphics::FrameResult frame;
        if (scene_viewport.width > 0.0f && scene_viewport.height > 0.0f) {
            frame = editor->BeginSceneFrame(prepare_draw_data);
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

    if (editor) {
        editor->Shutdown();
    }
    if (branding_texture) {
        engine.GetRenderer().DestroyTexture(branding_texture);
    }
    ShutdownImGui(true, true);
    engine.Shutdown();
    return running ? 0 : 1;
}
