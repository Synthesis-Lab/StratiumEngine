#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace Stratium::Editor::Detail {

    enum class startup_view {
        project_hub,
        workspace
    };

    constexpr startup_view initial_startup_view() noexcept
    {
        return startup_view::project_hub;
    }

    inline std::string project_window_title(
        std::string_view project_name, std::string_view scene_path)
    {
        if (project_name.empty()) {
            return "Stratium Engine";
        }
        const std::filesystem::path scene{scene_path};
        const auto scene_name = scene.stem().string();
        if (scene_name.empty()) {
            return std::string{project_name} + " - Stratium Engine";
        }
        return scene_name + " - " + std::string{project_name} +
               " - Stratium Engine";
    }

} // namespace Stratium::Editor::Detail
