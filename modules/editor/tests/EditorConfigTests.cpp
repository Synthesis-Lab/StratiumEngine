#include "EditorConfig.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

    using Stratium::Editor::Detail::EditorPreferences;
    using Stratium::Editor::Detail::LoadEditorPreferences;
    using Stratium::Editor::Detail::LoadProjectSettings;
    using Stratium::Editor::Detail::ProjectSettings;
    using Stratium::Editor::Detail::SaveEditorPreferences;
    using Stratium::Editor::Detail::SaveProjectSettings;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    class TemporaryDirectory {
    public:
        TemporaryDirectory()
        {
            const auto stamp =
                std::chrono::steady_clock::now().time_since_epoch().count();
            m_path = std::filesystem::temp_directory_path() /
                     ("StratiumEditorConfigTests-" + std::to_string(stamp));
            std::filesystem::create_directories(m_path);
        }

        ~TemporaryDirectory()
        {
            std::error_code error;
            std::filesystem::remove_all(m_path, error);
        }

        const std::filesystem::path& Path() const noexcept
        {
            return m_path;
        }

    private:
        std::filesystem::path m_path;
    };

    void WriteFile(
        const std::filesystem::path& path, const std::string& contents)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        Check(static_cast<bool>(file), "configuration fixture should be written");
    }

    std::string ReadFile(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return {std::istreambuf_iterator<char>{file},
                std::istreambuf_iterator<char>{}};
    }

    void TestDefaultsAndRoundTrip()
    {
        TemporaryDirectory directory;
        ProjectSettings project;
        EditorPreferences preferences;
        std::string error;

        Check(LoadProjectSettings(directory.Path() / ".stratium", project, error),
            "missing project configuration should use defaults");
        Check(project.startup_scene == "scenes/main.stratium",
            "project default startup scene should be set");
        Check(LoadEditorPreferences(directory.Path() / "preferences", preferences, error),
            "missing editor configuration should use defaults");
        Check(preferences.theme == "dark" &&
                  preferences.msaa_sample_count == 1 &&
                  preferences.ui_scale == 1.0f,
            "editor defaults should use Stratium Dark, 1x MSAA, and 100% scale");

        project.startup_scene = "scenes/campaign start.stratium";
        project.editor_font_asset = "fonts/interface.ttf";
        Check(SaveProjectSettings(directory.Path() / ".stratium", project, error),
            "project configuration should save");
        Check(ReadFile(directory.Path() / ".stratium" / "project.toml")
                      .find("stratium.project") !=
                  std::string::npos,
            "project configuration should be written as TOML");
        ProjectSettings loaded_project;
        Check(LoadProjectSettings(
                  directory.Path() / ".stratium", loaded_project, error) &&
                  loaded_project.startup_scene == project.startup_scene &&
                  loaded_project.editor_font_asset == project.editor_font_asset,
            "TOML project configuration should round-trip");
        project.startup_scene = "scenes/second.stratium";
        Check(SaveProjectSettings(directory.Path() / ".stratium", project, error),
            "existing project configuration should be atomically replaced");
        Check(LoadProjectSettings(
                  directory.Path() / ".stratium", loaded_project, error) &&
                  loaded_project.startup_scene == project.startup_scene &&
                  loaded_project.editor_font_asset == project.editor_font_asset,
            "replaced project configuration should contain the latest value");
        const auto project_file =
            directory.Path() / ".stratium" / "project.toml";
        const auto valid_project_contents = ReadFile(project_file);
        Check(!SaveProjectSettings(
                  directory.Path() / ".stratium",
                  ProjectSettings{"scenes/invalid.stratium", "../outside.ttf"},
                  error),
            "project font paths escaping the assets directory should be rejected");
        Check(ReadFile(project_file) == valid_project_contents,
            "rejected project configuration should preserve the existing file");

        preferences.theme = "light";
        preferences.msaa_sample_count = 4;
        preferences.ui_scale = 1.25f;
        Check(SaveEditorPreferences(
                  directory.Path() / "preferences", preferences, error),
            "editor preferences should save");
        EditorPreferences loaded_preferences;
        Check(LoadEditorPreferences(
                  directory.Path() / "preferences", loaded_preferences, error) &&
                  loaded_preferences.theme == "light" &&
                  loaded_preferences.msaa_sample_count == 4 &&
                  loaded_preferences.ui_scale == 1.25f,
            "TOML editor preferences should round-trip");
        preferences.theme = "dark";
        preferences.msaa_sample_count = 2;
        preferences.ui_scale = 0.9f;
        Check(SaveEditorPreferences(
                  directory.Path() / "preferences", preferences, error),
            "existing editor preferences should be atomically replaced");
        Check(LoadEditorPreferences(
                  directory.Path() / "preferences", loaded_preferences, error) &&
                  loaded_preferences.theme == "dark" &&
                  loaded_preferences.msaa_sample_count == 2 &&
                  loaded_preferences.ui_scale == 0.9f,
            "replaced editor preferences should contain the latest values");
    }

    void TestLegacyIniCompatibilityAndPreferenceMigration()
    {
        TemporaryDirectory directory;
        const auto metadata_directory = directory.Path() / ".stratium";
        const auto preferences_directory = directory.Path() / "preferences";
        WriteFile(
            metadata_directory / "project.ini",
            "STRATIUM_PROJECT 1\nstartup_scene \"scenes/legacy.stratium\"\n");
        WriteFile(preferences_directory / "theme.ini", "dark\n");
        WriteFile(
            preferences_directory / "msaa.ini",
            "STRATIUM_EDITOR_MSAA 1\nsample_count 2\n");
        WriteFile(
            preferences_directory / "editor.toml",
            "format = \"stratium.editor\"\nversion = 1\n"
            "theme = \"system\"\nmsaa_sample_count = 4\n");

        ProjectSettings project;
        EditorPreferences preferences;
        std::string error;
        Check(LoadProjectSettings(metadata_directory, project, error) &&
                  project.startup_scene == "scenes/legacy.stratium",
            "legacy project settings should remain readable");
        project.startup_scene = "scenes/migrated.stratium";
        Check(SaveProjectSettings(metadata_directory, project, error),
            "saving legacy project settings should write TOML");
        ProjectSettings reopened_project;
        Check(LoadProjectSettings(
                  metadata_directory, reopened_project, error) &&
                  reopened_project.startup_scene == project.startup_scene,
            "TOML project settings should take precedence over the legacy file");
        Check(std::filesystem::exists(metadata_directory / "project.ini"),
            "saving TOML should preserve the original legacy project settings");
        Check(LoadEditorPreferences(
                  preferences_directory, preferences, error) &&
                  preferences.theme == "dark" &&
                  preferences.msaa_sample_count == 4 &&
                  preferences.ui_scale == 1.0f,
            "version 1 system-theme preference should migrate to dark and 100% scale");
        const auto migrated_editor_contents =
            ReadFile(preferences_directory / "editor.toml");
        Check(migrated_editor_contents
                      .find("version = 2") != std::string::npos &&
                  migrated_editor_contents
                      .find("theme = 'dark'") != std::string::npos,
              "migrated editor preferences should be rewritten as version 2");
        Check(std::filesystem::exists(preferences_directory / "editor.toml"),
            "legacy editor preferences should migrate to TOML");
        Check(std::filesystem::exists(preferences_directory / "theme.ini") &&
                  std::filesystem::exists(preferences_directory / "msaa.ini"),
            "migration should preserve the original legacy files");
    }

    void TestMalformedAndUnsupportedConfigurationIsTransactional()
    {
        TemporaryDirectory directory;
        const auto metadata_directory = directory.Path() / ".stratium";
        const auto preferences_directory = directory.Path() / "preferences";
        std::string error;

        ProjectSettings project;
        project.startup_scene = "scenes/keep.stratium";
        WriteFile(
            metadata_directory / "project.toml",
            "format = \"stratium.project\"\nversion = 2\n"
            "startup_scene = \"scenes/unsupported.stratium\"\n");
        Check(!LoadProjectSettings(metadata_directory, project, error),
            "unsupported project schema versions should fail");
        Check(error.find("version") != std::string::npos &&
                  project.startup_scene == "scenes/keep.stratium",
            "invalid project configuration should preserve the current settings");

        EditorPreferences preferences{"dark", 4};
        Check(SaveEditorPreferences(
                  preferences_directory, preferences, error),
            "valid preferences should be available before failure checks");
        const auto valid_preferences = preferences_directory / "editor.toml";
        const auto valid_contents = ReadFile(valid_preferences);
        Check(!SaveEditorPreferences(
                  preferences_directory, EditorPreferences{"sepia", 4}, error),
            "invalid values should not be written to a configuration file");
        Check(ReadFile(valid_preferences) == valid_contents,
            "failed save should preserve the existing configuration file");

        WriteFile(
            preferences_directory / "editor.toml",
            "format = \"stratium.editor\"\nversion = 1\n"
            "theme = \"sepia\"\nmsaa_sample_count = 4\n");
        Check(!LoadEditorPreferences(
                  preferences_directory, preferences, error),
            "invalid editor preference values should fail");
        Check(error.find("theme") != std::string::npos &&
                  preferences.theme == "dark" &&
                  preferences.msaa_sample_count == 4,
            "invalid preferences should not partially modify the caller state");

        WriteFile(
            preferences_directory / "editor.toml",
            "format = [\nversion = 1\n");
        Check(!LoadEditorPreferences(
                  preferences_directory, preferences, error),
            "malformed TOML syntax should fail");
        Check(error.find("Malformed TOML") != std::string::npos &&
                  preferences.theme == "dark" &&
                  preferences.msaa_sample_count == 4,
            "TOML syntax errors should be reported without changing settings");
    }

} // namespace

int main()
{
    TestDefaultsAndRoundTrip();
    TestLegacyIniCompatibilityAndPreferenceMigration();
    TestMalformedAndUnsupportedConfigurationIsTransactional();
    std::cout << "Editor TOML configuration tests passed.\n";
    return EXIT_SUCCESS;
}
