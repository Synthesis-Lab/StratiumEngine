#include "ProjectLibrary.hpp"

#include "EditorConfig.hpp"
#include "StratiumEngine/Core/SceneSerializer.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace Stratium::Editor::Detail {
    namespace {

        using json = nlohmann::json;
        constexpr std::string_view library_format = "stratium.project-library";
        constexpr std::int64_t library_version = 1;

        bool create_default_scene_contents(
            std::string& contents, std::string& error)
        {
            World world;
            world.set_scene_type(World::scene_type::two_dimensional);
            const auto camera = world.CreateEntity("Camera");
            auto& camera_transform = world.AddTransform(camera);
            camera_transform.SetLocalPosition({0.0f, 0.0f, 100.0f});
            world.GetRegistry().Emplace<Graphics::camera_component>(camera);
            const auto light = world.CreateEntity("Light");
            world.AddTransform(light);
            world.GetRegistry().Emplace<Graphics::light_component>(light);
            const auto quad = world.CreateEntity("Quad");
            world.AddTransform(quad);
            world.GetRegistry().Emplace<Graphics::MeshRender2D>(
                quad,
                Graphics::MeshRender2D{
                    {}, 0, true, "stratium://primitives/quad-2d"});
            return SceneSerializer::Serialize(world, contents, error);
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

        std::string trim(std::string value)
        {
            const auto first = std::find_if_not(
                value.begin(), value.end(),
                [](unsigned char character) { return std::isspace(character); });
            const auto last = std::find_if_not(
                value.rbegin(), value.rend(),
                [](unsigned char character) { return std::isspace(character); })
                                  .base();
            if (first >= last) {
                return {};
            }
            return std::string{first, last};
        }

        bool valid_display_name(std::string& name, std::string& error)
        {
            name = trim(std::move(name));
            if (name.empty() || name.size() > 160 ||
                name.find('\0') != std::string::npos) {
                error = "Project display name must contain 1 to 160 characters.";
                return false;
            }
            return true;
        }

        bool path_is_within(
            const std::filesystem::path& root,
            const std::filesystem::path& candidate)
        {
            if (candidate == root) {
                return false;
            }
            const auto relative = candidate.lexically_relative(root);
            return !relative.empty() && !relative.is_absolute() &&
                   *relative.begin() != "..";
        }

        bool write_atomically(
            const std::filesystem::path& path, std::string_view contents,
            std::string& error)
        {
            std::error_code fs_error;
            std::filesystem::create_directories(path.parent_path(), fs_error);
            if (fs_error) {
                error = "Could not create project library directory: " +
                        fs_error.message();
                return false;
            }
            static std::atomic_uint64_t sequence{0};
            auto temporary = path;
#ifdef _WIN32
            const auto process_id =
                static_cast<std::uint64_t>(::GetCurrentProcessId());
#else
            const auto process_id = static_cast<std::uint64_t>(::getpid());
#endif
            const auto timestamp =
                std::chrono::steady_clock::now().time_since_epoch().count();
            temporary += ".tmp-" + std::to_string(process_id) + "-" +
                         std::to_string(timestamp) + "-" + std::to_string(
                             sequence.fetch_add(1, std::memory_order_relaxed));
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            if (!file) {
                error = "Could not create temporary project library file.";
                return false;
            }
            file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
            file.flush();
            if (!file) {
                error = "Could not write project library completely.";
                file.close();
                std::filesystem::remove(temporary, fs_error);
                return false;
            }
            file.close();
            if (!file) {
                error = "Could not close temporary project library file.";
                std::filesystem::remove(temporary, fs_error);
                return false;
            }
#ifdef _WIN32
            if (!MoveFileExW(
                    temporary.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                error = "Could not atomically replace project library (Windows error " +
                        std::to_string(::GetLastError()) + ").";
                std::filesystem::remove(temporary, fs_error);
                return false;
            }
#else
            std::filesystem::rename(temporary, path, fs_error);
            if (fs_error) {
                error = "Could not atomically replace project library: " +
                        fs_error.message();
                std::filesystem::remove(temporary, fs_error);
                return false;
            }
#endif
            error.clear();
            return true;
        }

        std::int64_t now_ticks()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                .count();
        }

        std::string default_name(const std::filesystem::path& path)
        {
            const auto name = path_to_utf8(path.filename());
            return name.empty() ? path_to_utf8(path.root_name()) : name;
        }

        std::vector<project_entry>::iterator find_project(
            std::vector<project_entry>& projects,
            const std::filesystem::path& path)
        {
            return std::find_if(
                projects.begin(), projects.end(),
                [&path](const project_entry& project) {
                    return project.path == path;
                });
        }

        bool atomic_project_file(
            const std::filesystem::path& path, std::string_view contents,
            std::string& error)
        {
            return write_atomically(path, contents, error);
        }

    } // namespace

    project_library::project_library(std::filesystem::path library_file)
        : m_library_file(std::move(library_file))
    {
    }

    bool validate_project(
        const std::filesystem::path& project_directory,
        std::filesystem::path& normalized_directory,
        std::string& display_name, std::string& error)
    {
        std::error_code fs_error;
        const auto root =
            std::filesystem::canonical(project_directory, fs_error);
        if (fs_error || !std::filesystem::is_directory(root, fs_error) ||
            fs_error) {
            error = "Project directory is missing or inaccessible.";
            return false;
        }
        const auto metadata_directory = root / ".stratium";
        const auto project_toml = metadata_directory / "project.toml";
        const auto legacy_project_ini = metadata_directory / "project.ini";
        const bool project_toml_exists =
            std::filesystem::exists(project_toml, fs_error);
        const bool has_project_toml = project_toml_exists;
        if (fs_error) {
            error = "Could not inspect project settings: " + fs_error.message();
            return false;
        }
        if (project_toml_exists &&
            !std::filesystem::is_regular_file(project_toml, fs_error)) {
            error = "Project TOML settings are not a regular file.";
            return false;
        }
        const bool legacy_settings_exist =
            std::filesystem::exists(legacy_project_ini, fs_error);
        if (fs_error) {
            error = "Could not inspect project settings: " + fs_error.message();
            return false;
        }
        const bool has_legacy_settings = legacy_settings_exist &&
            std::filesystem::is_regular_file(legacy_project_ini, fs_error);
        if (fs_error || (!has_project_toml && !has_legacy_settings)) {
            error = fs_error
                ? "Could not inspect project settings: " + fs_error.message()
                : "Project metadata is missing .stratium/project.toml.";
            return false;
        }
        const auto actual_metadata_file = std::filesystem::canonical(
            has_project_toml ? project_toml : legacy_project_ini, fs_error);
        if (fs_error || !path_is_within(root, actual_metadata_file)) {
            error = fs_error
                ? "Could not resolve project settings: " + fs_error.message()
                : "Project settings resolve outside the project directory.";
            return false;
        }
        ProjectSettings settings;
        if (!LoadProjectSettings(metadata_directory, settings, error)) {
            error = "Project metadata is invalid: " + error;
            return false;
        }
        const std::filesystem::path relative{settings.startup_scene};
        if (relative.empty() || relative.is_absolute() ||
            relative.has_root_name() || settings.startup_scene.size() >= 512 ||
            settings.startup_scene.find('\0') != std::string::npos) {
            error = "Project startup scene path is invalid.";
            return false;
        }
        for (const auto& component : relative) {
            if (component == "." || component == "..") {
                error = "Project startup scene must stay inside the project.";
                return false;
            }
        }
        auto scene_extension = relative.extension().string();
        std::transform(
            scene_extension.begin(), scene_extension.end(),
            scene_extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        if (scene_extension != ".stratium") {
            error = "Project startup scene must be a .stratium file.";
            return false;
        }
        const auto startup_scene =
            std::filesystem::canonical(root / relative, fs_error);
        if (fs_error || startup_scene == root ||
            !std::filesystem::is_regular_file(startup_scene, fs_error) ||
            fs_error) {
            error = "Project startup scene is missing or inaccessible.";
            return false;
        }
        if (!path_is_within(root, startup_scene)) {
            error = "Project startup scene resolves outside the project.";
            return false;
        }
        normalized_directory = root;
        display_name = default_name(root);
        error.clear();
        return true;
    }

    bool project_library::load(std::string& error)
    {
        std::error_code fs_error;
        if (!std::filesystem::exists(m_library_file, fs_error)) {
            if (fs_error) {
                error = "Could not inspect project library: " + fs_error.message();
                return false;
            }
            m_projects.clear();
            error.clear();
            return true;
        }
        std::ifstream file(m_library_file, std::ios::binary);
        if (!file) {
            error = "Could not open project library.";
            return false;
        }
        try {
            const auto document = json::parse(
                std::istreambuf_iterator<char>{file},
                std::istreambuf_iterator<char>{});
            if (!document.is_object() ||
                document.value("format", std::string{}) != library_format ||
                document.value("version", std::int64_t{}) != library_version ||
                !document.contains("projects") ||
                !document["projects"].is_array()) {
                error = "Project library has an invalid or unsupported format.";
                return false;
            }
            std::vector<project_entry> parsed_projects;
            for (const auto& item : document["projects"]) {
                if (!item.is_object() || !item.contains("path") ||
                    !item["path"].is_string() ||
                    !item.contains("display_name") ||
                    !item["display_name"].is_string() ||
                    !item.contains("favorite") ||
                    !item["favorite"].is_boolean()) {
                    error = "Project library contains an invalid entry.";
                    return false;
                }
                std::filesystem::path normalized_path;
                std::string validated_name;
                std::string validation_error;
                if (!validate_project(
                        path_from_utf8(item["path"].get<std::string>()),
                        normalized_path,
                        validated_name, validation_error)) {
                    continue;
                }
                std::string name = item["display_name"].get<std::string>();
                if (!valid_display_name(name, validation_error)) {
                    continue;
                }
                if (find_project(parsed_projects, normalized_path) !=
                    parsed_projects.end()) {
                    continue;
                }
                const auto opened = item.value("last_opened", std::int64_t{});
                parsed_projects.push_back({
                    std::move(normalized_path), std::move(name),
                    item["favorite"].get<bool>(), opened});
            }
            m_projects = std::move(parsed_projects);
        } catch (const json::exception& exception) {
            error = "Project library is malformed: " +
                    std::string{exception.what()};
            return false;
        }
        error.clear();
        return true;
    }

    bool project_library::save(std::string& error) const
    {
        json projects = json::array();
        for (const auto& project : m_projects) {
            projects.push_back({
                {"path", path_to_utf8(project.path)},
                {"display_name", project.display_name},
                {"favorite", project.favorite},
                {"last_opened", project.last_opened}});
        }
        const json document{
            {"format", library_format},
            {"version", library_version},
            {"projects", std::move(projects)}};
        return write_atomically(
            m_library_file, document.dump(2) + "\n", error);
    }

    bool project_library::create(
        const std::filesystem::path& parent_directory,
        std::string display_name, project_entry& entry, std::string& error)
    {
        if (!valid_display_name(display_name, error)) {
            return false;
        }
        std::error_code fs_error;
        const auto parent = std::filesystem::canonical(parent_directory, fs_error);
        if (fs_error || !std::filesystem::is_directory(parent, fs_error) ||
            fs_error) {
            error = "Choose an existing folder for the new project.";
            return false;
        }
        auto folder_name = display_name;
        for (auto& character : folder_name) {
            if (character == '<' || character == '>' || character == ':' ||
                character == '"' || character == '/' || character == '\\' ||
                character == '|' || character == '?' || character == '*') {
                character = '_';
            }
        }
        const auto project_directory = parent / path_from_utf8(folder_name);
        if (std::filesystem::exists(project_directory, fs_error) || fs_error) {
            error = fs_error ? "Could not inspect project destination: " +
                                   fs_error.message()
                             : "A folder with that project name already exists.";
            return false;
        }
        if (!std::filesystem::create_directory(project_directory, fs_error) ||
            fs_error) {
            error = "Could not create project folder: " + fs_error.message();
            return false;
        }
        bool created_successfully = false;
        const auto rollback = [&]() {
            if (!created_successfully) {
                std::error_code ignored;
                std::filesystem::remove_all(project_directory, ignored);
            }
        };
        if (!std::filesystem::create_directories(
                project_directory / ".stratium", fs_error) ||
            fs_error ||
            !std::filesystem::create_directories(
                project_directory / "scenes", fs_error) ||
            fs_error) {
            error = "Could not create project structure: " + fs_error.message();
            rollback();
            return false;
        }
        ProjectSettings settings;
        std::string default_scene;
        if (!create_default_scene_contents(default_scene, error) ||
            !SaveProjectSettings(
               project_directory / ".stratium", settings, error) ||
            !atomic_project_file(
               project_directory / settings.startup_scene,
               default_scene, error)) {
            rollback();
            return false;
        }
        created_successfully = true;
        if (import_project(
                project_directory, std::move(display_name), entry, error)) {
            return true;
        }
        std::filesystem::remove_all(project_directory, fs_error);
        return false;
    }

    bool project_library::import_project(
        const std::filesystem::path& project_directory,
        std::string display_name, project_entry& entry, std::string& error)
    {
        if (!valid_display_name(display_name, error)) {
            return false;
        }
        std::filesystem::path normalized_path;
        std::string folder_name;
        if (!validate_project(
                project_directory, normalized_path, folder_name, error)) {
            return false;
        }
        auto found = find_project(m_projects, normalized_path);
        const bool already_listed = found != m_projects.end();
        const auto previous_display_name =
            already_listed ? found->display_name : std::string{};
        if (already_listed) {
            found->display_name = std::move(display_name);
        } else {
            m_projects.push_back(
                {std::move(normalized_path), std::move(display_name), false, 0});
        }
        if (!save(error)) {
            if (already_listed) {
                found->display_name = previous_display_name;
            } else {
                m_projects.pop_back();
            }
            return false;
        }
        entry = already_listed ? *found : m_projects.back();
        return true;
    }

    bool project_library::rename_project(
        const std::filesystem::path& project_directory,
        std::string display_name, std::string& error)
    {
        if (!valid_display_name(display_name, error)) {
            return false;
        }
        std::filesystem::path normalized_path;
        std::string ignored_name;
        if (!validate_project(
                project_directory, normalized_path, ignored_name, error)) {
            return false;
        }
        auto found = find_project(m_projects, normalized_path);
        if (found == m_projects.end()) {
            error = "Project is not in the library.";
            return false;
        }
        const auto previous = found->display_name;
        found->display_name = std::move(display_name);
        if (!save(error)) {
            found->display_name = previous;
            return false;
        }
        return true;
    }

    bool project_library::set_favorite(
        const std::filesystem::path& project_directory, bool favorite,
        std::string& error)
    {
        std::filesystem::path normalized_path;
        std::string ignored_name;
        if (!validate_project(
                project_directory, normalized_path, ignored_name, error)) {
            return false;
        }
        auto found = find_project(m_projects, normalized_path);
        if (found == m_projects.end()) {
            error = "Project is not in the library.";
            return false;
        }
        const bool previous = found->favorite;
        found->favorite = favorite;
        if (!save(error)) {
            found->favorite = previous;
            return false;
        }
        return true;
    }

    bool project_library::mark_opened(
        const std::filesystem::path& project_directory, std::string& error)
    {
        std::error_code fs_error;
        const auto normalized_path =
            std::filesystem::weakly_canonical(project_directory, fs_error);
        if (fs_error) {
            error = "Could not resolve project path: " + fs_error.message();
            return false;
        }
        auto found = find_project(m_projects, normalized_path);
        if (found == m_projects.end()) {
            error = "Project is not in the library.";
            return false;
        }
        const auto previous = found->last_opened;
        found->last_opened = now_ticks();
        if (!save(error)) {
            found->last_opened = previous;
            return false;
        }
        return true;
    }

    bool project_library::remove_project(
        const std::filesystem::path& project_directory, std::string& error)
    {
        std::error_code fs_error;
        auto normalized_path =
            std::filesystem::weakly_canonical(project_directory, fs_error);
        if (fs_error) {
            error = "Could not resolve project path: " + fs_error.message();
            return false;
        }
        auto found = find_project(m_projects, normalized_path);
        if (found == m_projects.end()) {
            error = "Project is not in the library.";
            return false;
        }
        const auto position =
            static_cast<std::size_t>(found - m_projects.begin());
        const auto removed = *found;
        m_projects.erase(found);
        if (!save(error)) {
            m_projects.insert(
                m_projects.begin() + static_cast<std::ptrdiff_t>(position),
                removed);
            return false;
        }
        return true;
    }

    bool project_library::scan_folder(
        const std::filesystem::path& selected_folder,
        std::size_t& imported_count, std::string& error)
    {
        std::error_code fs_error;
        const auto folder =
            std::filesystem::canonical(selected_folder, fs_error);
        if (fs_error || !std::filesystem::is_directory(folder, fs_error) ||
            fs_error) {
            error = "Selected scan folder is missing or inaccessible.";
            return false;
        }
        imported_count = 0;
        std::string import_error;
        const auto import_candidate =
            [this, &imported_count, &import_error](
                const std::filesystem::path& candidate) {
                std::filesystem::path normalized_path;
                std::string name;
                std::string validation_error;
                if (!validate_project(
                        candidate, normalized_path, name, validation_error)) {
                    return;
                }
                if (find_project(m_projects, normalized_path) !=
                    m_projects.end()) {
                    return;
                }
                project_entry entry;
                if (import_project(candidate, name, entry, validation_error)) {
                    ++imported_count;
                } else if (import_error.empty()) {
                    import_error = std::move(validation_error);
                }
            };
        std::filesystem::path ignored_path;
        std::string ignored_name;
        std::string validation_error;
        if (validate_project(folder, ignored_path, ignored_name, validation_error)) {
            import_candidate(folder);
        }
        for (std::filesystem::directory_iterator iterator(
                 folder, std::filesystem::directory_options::skip_permission_denied,
                 fs_error),
             end;
             !fs_error && iterator != end; iterator.increment(fs_error)) {
            const auto status = iterator->symlink_status(fs_error);
            if (fs_error) {
                fs_error.clear();
                continue;
            }
            if (std::filesystem::is_directory(status)) {
                import_candidate(iterator->path());
            }
        }
        if (fs_error) {
            error = "Could not scan selected folder: " + fs_error.message();
            return false;
        }
        if (!import_error.empty()) {
            error = "Could not add a discovered project: " + import_error;
            return false;
        }
        error.clear();
        return true;
    }

    const std::vector<project_entry>& project_library::projects() const noexcept
    {
        return m_projects;
    }

} // namespace Stratium::Editor::Detail
