#include "EditorConfig.hpp"

#include <toml++/toml.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Stratium::Editor::Detail {
    namespace {

        constexpr std::string_view ProjectFormat = "stratium.project";
        constexpr std::string_view EditorFormat = "stratium.editor";
        constexpr std::int64_t CurrentVersion = 1;
        constexpr std::int64_t current_editor_version = 2;

        bool ReadFile(
            const std::filesystem::path& path,
            std::string& contents,
            std::string& error)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                error = "Could not open configuration file: " + path.string();
                return false;
            }
            std::string read{
                std::istreambuf_iterator<char>{file},
                std::istreambuf_iterator<char>{}};
            if (file.bad()) {
                error = "Could not read configuration file: " + path.string();
                return false;
            }
            contents = std::move(read);
            return true;
        }

        bool ParseToml(
            const std::filesystem::path& path,
            toml::table& document,
            std::string& error)
        {
            std::string contents;
            if (!ReadFile(path, contents, error)) {
                return false;
            }
#if TOML_EXCEPTIONS
            try {
                document = toml::parse(contents);
            } catch (const toml::parse_error& exception) {
                error = "Malformed TOML configuration '" + path.string() +
                        "': " + exception.what();
                return false;
            }
#else
            auto parsed = toml::parse(contents);
            if (!parsed) {
                error = "Malformed TOML configuration '" + path.string() +
                        "': " + std::string{parsed.error().description()};
                return false;
            }
            document = std::move(parsed).table();
#endif
            return true;
        }

        bool HasFile(
            const std::filesystem::path& path,
            bool& exists,
            std::string& error)
        {
            std::error_code filesystem_error;
            exists = std::filesystem::exists(path, filesystem_error);
            if (filesystem_error) {
                error = "Could not inspect configuration file '" +
                        path.string() + "': " + filesystem_error.message();
                return false;
            }
            return true;
        }

        bool WriteAtomically(
            const std::filesystem::path& path,
            std::string_view contents,
            std::string& error)
        {
            std::error_code filesystem_error;
            std::filesystem::create_directories(
                path.parent_path(), filesystem_error);
            if (filesystem_error) {
                error = "Could not create configuration directory '" +
                        path.parent_path().string() + "': " +
                        filesystem_error.message();
                return false;
            }

            static std::atomic_uint64_t temporary_sequence{0};
            auto temporary_path = path;
            temporary_path += ".tmp-" + std::to_string(
                temporary_sequence.fetch_add(1, std::memory_order_relaxed));
            std::ofstream file(
                temporary_path, std::ios::binary | std::ios::trunc);
            if (!file) {
                error = "Could not write temporary configuration file '" +
                        temporary_path.string() + "'.";
                return false;
            }
            file.write(
                contents.data(), static_cast<std::streamsize>(contents.size()));
            file.flush();
            if (!file) {
                error = "Could not write configuration file completely: " +
                        path.string();
                file.close();
                std::filesystem::remove(temporary_path, filesystem_error);
                return false;
            }
            file.close();
            if (!file) {
                error = "Could not close temporary configuration file: " +
                        temporary_path.string();
                std::filesystem::remove(temporary_path, filesystem_error);
                return false;
            }

#ifdef _WIN32
            if (!MoveFileExW(
                    temporary_path.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                error = "Could not replace configuration file '" +
                        path.string() + "' (Windows error " +
                        std::to_string(::GetLastError()) + ").";
                std::filesystem::remove(temporary_path, filesystem_error);
                return false;
            }
#else
            std::filesystem::rename(temporary_path, path, filesystem_error);
            if (filesystem_error) {
                error = "Could not replace configuration file '" +
                        path.string() + "': " + filesystem_error.message();
                std::filesystem::remove(temporary_path, filesystem_error);
                return false;
            }
#endif
            error.clear();
            return true;
        }

        bool ValidateHeader(
            const toml::table& document,
            std::string_view expected_format,
            const std::filesystem::path& path,
            std::string& error)
        {
            const auto format = document["format"].value<std::string>();
            if (!format || *format != expected_format) {
                error = "Configuration has an invalid or missing format identifier: " +
                        path.string();
                return false;
            }
            const auto version = document["version"].value<std::int64_t>();
            if (!version) {
                error = "Configuration is missing an integer schema version: " +
                        path.string();
                return false;
            }
            if (*version != CurrentVersion) {
                error = "Unsupported configuration version " +
                        std::to_string(*version) + ": " + path.string();
                return false;
            }
            return true;
        }

        bool IsValidTheme(std::string_view theme)
        {
            return theme == "dark" || theme == "light";
        }

        bool is_valid_legacy_theme(std::string_view theme)
        {
            return theme == "system" || IsValidTheme(theme);
        }

        bool is_valid_ui_scale(float scale)
        {
            return std::isfinite(scale) && scale >= 0.75f && scale <= 1.5f;
        }

        bool IsValidSampleCount(std::uint32_t sample_count)
        {
            return sample_count == 1 || sample_count == 2 ||
                   sample_count == 4 || sample_count == 8;
        }

        bool IsValidFontAssetPath(std::string_view asset_path)
        {
            if (asset_path.empty()) {
                return true;
            }
            if (asset_path.find('\0') != std::string_view::npos ||
                asset_path.find('\\') != std::string_view::npos) {
                return false;
            }
            const std::filesystem::path relative{std::string{asset_path}};
            if (relative.is_absolute() || relative.has_root_name()) {
                return false;
            }
            for (const auto& component : relative) {
                if (component == "." || component == ".." ||
                    component.empty()) {
                    return false;
                }
            }
            auto extension = relative.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            return extension == ".ttf";
        }

        bool ReadLegacyProjectSettings(
            const std::filesystem::path& path,
            ProjectSettings& settings,
            std::string& error)
        {
            std::ifstream file(path, std::ios::binary);
            std::string header;
            std::string key;
            std::string startup_scene;
            unsigned int version = 0;
            if (!file || !(file >> header >> version) ||
                header != "STRATIUM_PROJECT" || version != 1 ||
                !(file >> key >> std::quoted(startup_scene)) ||
                key != "startup_scene") {
                error = "Legacy project settings are malformed: " + path.string();
                return false;
            }
            file >> std::ws;
            if (!file.eof()) {
                error = "Legacy project settings contain unexpected data: " +
                        path.string();
                return false;
            }
            settings.startup_scene = std::move(startup_scene);
            return true;
        }

        bool ReadLegacyEditorPreferences(
            const std::filesystem::path& directory,
            EditorPreferences& preferences,
            bool& found_legacy,
            std::string& error)
        {
            const auto theme_path = directory / "theme.ini";
            bool theme_exists = false;
            if (!HasFile(theme_path, theme_exists, error)) {
                return false;
            }
            if (theme_exists) {
                std::ifstream file(theme_path, std::ios::binary);
                std::string theme;
                if (!file || !(file >> theme)) {
                    error = "Legacy theme preference is malformed: " +
                            theme_path.string();
                    return false;
                }
                file >> std::ws;
                if (!file.eof() || !is_valid_legacy_theme(theme)) {
                    error = "Legacy theme preference has an invalid value: " +
                            theme_path.string();
                    return false;
                }
                preferences.theme = theme == "light" ? "light" : "dark";
                found_legacy = true;
            }

            const auto msaa_path = directory / "msaa.ini";
            bool msaa_exists = false;
            if (!HasFile(msaa_path, msaa_exists, error)) {
                return false;
            }
            if (msaa_exists) {
                std::ifstream file(msaa_path, std::ios::binary);
                std::string header;
                std::string key;
                std::uint32_t version = 0;
                std::uint32_t sample_count = 0;
                if (!file || !(file >> header >> version >> key >> sample_count) ||
                    header != "STRATIUM_EDITOR_MSAA" || version != 1 ||
                    key != "sample_count" || !IsValidSampleCount(sample_count)) {
                    error = "Legacy MSAA preference is malformed: " +
                            msaa_path.string();
                    return false;
                }
                file >> std::ws;
                if (!file.eof()) {
                    error = "Legacy MSAA preference contains unexpected data: " +
                            msaa_path.string();
                    return false;
                }
                preferences.msaa_sample_count = sample_count;
                found_legacy = true;
            }
            return true;
        }

    } // namespace

    bool LoadProjectSettings(
        const std::filesystem::path& metadata_directory,
        ProjectSettings& settings,
        std::string& error)
    {
        const auto toml_path = metadata_directory / "project.toml";
        bool toml_exists = false;
        if (!HasFile(toml_path, toml_exists, error)) {
            return false;
        }

        ProjectSettings parsed;
        if (!toml_exists) {
            const auto legacy_path = metadata_directory / "project.ini";
            bool legacy_exists = false;
            if (!HasFile(legacy_path, legacy_exists, error)) {
                return false;
            }
            if (legacy_exists &&
                !ReadLegacyProjectSettings(legacy_path, parsed, error)) {
                return false;
            }
            settings = std::move(parsed);
            error.clear();
            return true;
        }

        toml::table document;
        if (!ParseToml(toml_path, document, error) ||
            !ValidateHeader(document, ProjectFormat, toml_path, error)) {
            return false;
        }
        const auto startup_scene =
            document["startup_scene"].value<std::string>();
        if (!startup_scene) {
            error = "Project TOML is missing the string startup_scene: " +
                    toml_path.string();
            return false;
        }
        parsed.startup_scene = *startup_scene;
        if (const auto font_asset =
                document["editor_font_asset"].value<std::string>()) {
            if (!IsValidFontAssetPath(*font_asset)) {
                error = "Project TOML editor_font_asset must be an assets-relative "
                        ".ttf path: " + toml_path.string();
                return false;
            }
            parsed.editor_font_asset = *font_asset;
        } else if (document.contains("editor_font_asset")) {
            error = "Project TOML editor_font_asset must be a string: " +
                    toml_path.string();
            return false;
        }
        settings = std::move(parsed);
        error.clear();
        return true;
    }

    bool SaveProjectSettings(
        const std::filesystem::path& metadata_directory,
        const ProjectSettings& settings,
        std::string& error)
    {
        if (settings.startup_scene.empty() ||
            settings.startup_scene.find('\0') != std::string::npos ||
            !IsValidFontAssetPath(settings.editor_font_asset)) {
            error = "Project startup scene cannot be empty and editor_font_asset "
                    "must be a safe assets-relative .ttf path.";
            return false;
        }
        const auto path = metadata_directory / "project.toml";
        const toml::table document{
            {"format", std::string{ProjectFormat}},
            {"version", CurrentVersion},
            {"startup_scene", settings.startup_scene},
            {"editor_font_asset", settings.editor_font_asset}
        };
        std::ostringstream stream;
        stream << document;
        const auto serialized = stream.str();
        return WriteAtomically(path, serialized, error);
    }

    bool LoadEditorPreferences(
        const std::filesystem::path& preferences_directory,
        EditorPreferences& preferences,
        std::string& error)
    {
        const auto toml_path = preferences_directory / "editor.toml";
        bool toml_exists = false;
        if (!HasFile(toml_path, toml_exists, error)) {
            return false;
        }

        EditorPreferences parsed;
        if (!toml_exists) {
            bool found_legacy = false;
            if (!ReadLegacyEditorPreferences(
                    preferences_directory, parsed, found_legacy, error)) {
                return false;
            }
            if (found_legacy &&
                !SaveEditorPreferences(
                    preferences_directory, parsed, error)) {
                return false;
            }
            preferences = std::move(parsed);
            error.clear();
            return true;
        }

        toml::table document;
        if (!ParseToml(toml_path, document, error)) {
            return false;
        }
        const auto format = document["format"].value<std::string>();
        const auto version = document["version"].value<std::int64_t>();
        if (!format || *format != EditorFormat || !version ||
            (*version != 1 && *version != current_editor_version)) {
            error = "Editor TOML has an invalid or unsupported format version: " +
                    toml_path.string();
            return false;
        }
        const auto theme = document["theme"].value<std::string>();
        if (!theme || !is_valid_legacy_theme(*theme)) {
            error = "Editor TOML has an invalid or missing theme value: " +
                    toml_path.string();
            return false;
        }
        const auto sample_count =
            document["msaa_sample_count"].value<std::int64_t>();
        if (!sample_count || *sample_count < 1 ||
            *sample_count > std::numeric_limits<std::uint32_t>::max() ||
            !IsValidSampleCount(static_cast<std::uint32_t>(*sample_count))) {
            error = "Editor TOML has an invalid or missing MSAA sample count: " +
                    toml_path.string();
            return false;
        }
        parsed.theme = *theme == "light" ? "light" : "dark";
        parsed.msaa_sample_count =
            static_cast<std::uint32_t>(*sample_count);
        const auto scale = document["ui_scale"].value<double>();
        if (*version >= current_editor_version) {
            if (!scale || !std::isfinite(*scale) ||
                *scale < 0.75 || *scale > 1.5) {
                error = "Editor TOML has an invalid or missing UI scale: " +
                        toml_path.string();
                return false;
            }
            parsed.ui_scale = static_cast<float>(*scale);
        } else {
            parsed.ui_scale = scale && std::isfinite(*scale) &&
                                      *scale >= 0.75 && *scale <= 1.5
                                  ? static_cast<float>(*scale)
                                  : 1.0f;
        }
        if (*version == 1 || *theme == "system") {
            if (!SaveEditorPreferences(
                    preferences_directory, parsed, error)) {
                return false;
            }
        }
        preferences = std::move(parsed);
        error.clear();
        return true;
    }

    bool SaveEditorPreferences(
        const std::filesystem::path& preferences_directory,
        const EditorPreferences& preferences,
        std::string& error)
    {
        if (!IsValidTheme(preferences.theme)) {
            error = "Editor theme preference is invalid.";
            return false;
        }
        if (!is_valid_ui_scale(preferences.ui_scale)) {
            error = "Editor UI scale preference is invalid.";
            return false;
        }
        if (!IsValidSampleCount(preferences.msaa_sample_count)) {
            error = "Editor MSAA sample count is invalid.";
            return false;
        }
        const auto path = preferences_directory / "editor.toml";
        const toml::table document{
            {"format", std::string{EditorFormat}},
            {"version", current_editor_version},
            {"theme", preferences.theme},
            {"msaa_sample_count", preferences.msaa_sample_count},
            {"ui_scale", preferences.ui_scale}
        };
        std::ostringstream stream;
        stream << document;
        const auto serialized = stream.str();
        return WriteAtomically(path, serialized, error);
    }

} // namespace Stratium::Editor::Detail
