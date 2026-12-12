#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace Stratium::Editor::Detail {

    struct ProjectSettings {
        std::string startup_scene = "scenes/main.stratium";
        std::string editor_font_asset;
    };

    struct EditorPreferences {
        std::string theme = "dark";
        std::uint32_t msaa_sample_count = 1;
        float ui_scale = 1.0f;
    };

    bool LoadProjectSettings(
        const std::filesystem::path& metadata_directory,
        ProjectSettings& settings,
        std::string& error);
    bool SaveProjectSettings(
        const std::filesystem::path& metadata_directory,
        const ProjectSettings& settings,
        std::string& error);

    bool LoadEditorPreferences(
        const std::filesystem::path& preferences_directory,
        EditorPreferences& preferences,
        std::string& error);
    bool SaveEditorPreferences(
        const std::filesystem::path& preferences_directory,
        const EditorPreferences& preferences,
        std::string& error);

} // namespace Stratium::Editor::Detail
