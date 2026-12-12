#pragma once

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
        return "Stratium Engine — " + std::string{project_name} + " — " +
               std::string{scene_path};
    }

} // namespace Stratium::Editor::Detail
