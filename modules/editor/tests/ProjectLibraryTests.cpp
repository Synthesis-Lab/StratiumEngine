#include "EditorConfig.hpp"
#include "ProjectLibrary.hpp"

#include "StratiumEngine/Core/SceneSerializer.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

    void check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    class test_directory {
    public:
        test_directory()
        {
            const auto stamp =
                std::chrono::steady_clock::now().time_since_epoch().count();
            m_path = std::filesystem::current_path() /
                     (".stratium-project-library-test-" +
                      std::to_string(stamp));
            check(std::filesystem::create_directory(m_path),
                  "test directory should be uniquely created");
        }

        ~test_directory()
        {
            std::error_code error;
            std::filesystem::remove_all(m_path, error);
        }

        const std::filesystem::path& path() const noexcept
        {
            return m_path;
        }

    private:
        std::filesystem::path m_path;
    };

    void test_create_import_metadata_operations_and_non_destructive_remove()
    {
        test_directory directory;
        const auto library_path = directory.path() / "preferences" / "projects.json";
        Stratium::Editor::Detail::project_library library{library_path};
        std::string error;
        check(library.load(error) && library.projects().empty(),
              "missing project library should start empty");

        Stratium::Editor::Detail::project_entry created;
        const bool created_ok = library.create(
            directory.path(), "  Sample Game  ", created, error);
        if (!created_ok) {
            std::cerr << "Project creation error: " << error << '\n';
        }
        check(created_ok,
              "project creation should write valid metadata and startup scene");
        check(created.display_name == "Sample Game" &&
                  std::filesystem::is_regular_file(
                      created.path / "scenes" / "main.stratium"),
              "created project should be trimmed and contain its startup scene");
        Stratium::World world;
        check(Stratium::SceneSerializer::Load(
                  world, created.path / "scenes" / "main.stratium", error),
              "created project's startup scene should load with SceneSerializer");
        check(world.get_scene_type() ==
                  Stratium::World::scene_type::two_dimensional,
              "new projects should start with a 2D scene");
        bool has_camera = false;
        bool has_light = false;
        bool has_quad = false;
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            has_camera = has_camera || world.GetRegistry().Has<
                Stratium::Graphics::camera_component>(entity);
            has_light = has_light || world.GetRegistry().Has<
                Stratium::Graphics::light_component>(entity);
            has_quad = has_quad || world.GetRegistry().Has<
                Stratium::Graphics::MeshRender2D>(entity);
        }
        check(has_camera && has_light && has_quad,
              "new project scenes should include Camera, Light, and Quad");

        Stratium::Editor::Detail::project_library reloaded{library_path};
        check(reloaded.load(error) && reloaded.projects().size() == 1,
              "project entries should persist across library reloads");
        check(reloaded.set_favorite(created.path, true, error),
              "favorite state should be editable");
        check(reloaded.rename_project(created.path, "Renamed", error),
              "display name should be editable without moving project files");

        Stratium::Editor::Detail::project_entry imported;
        check(reloaded.import_project(
                  created.path, "Imported label", imported, error) &&
                  imported.display_name == "Imported label" &&
                  reloaded.projects().size() == 1 &&
                  reloaded.projects().front().favorite,
              "importing an existing entry should update its display name");
        check(reloaded.mark_opened(created.path, error) &&
                  reloaded.projects().front().last_opened > 0,
              "opening a project should persist recent-use metadata");
        check(reloaded.remove_project(created.path, error),
              "project removal should remove its library record");
        check(reloaded.projects().empty() &&
                  std::filesystem::is_regular_file(
                      created.path / "scenes" / "main.stratium"),
              "removing a project should not delete project files");
    }

    void test_import_validation_and_shallow_folder_scan()
    {
        test_directory directory;
        Stratium::Editor::Detail::project_library library{
            directory.path() / "projects.json"};
        std::string error;
        check(library.load(error), "new project library should load");
        std::filesystem::create_directories(
            directory.path() / "invalid" / ".stratium");
        Stratium::Editor::Detail::project_entry invalid;
        check(!library.import_project(
                  directory.path() / "invalid", "Invalid", invalid, error),
              "projects without a valid startup scene should be rejected");

        Stratium::Editor::Detail::project_entry direct;
        check(library.create(
                  directory.path() / "unused-parent", "Nested", direct, error) == false,
              "creation should reject a missing parent directory");

        const auto scan_root = directory.path() / "scan";
        std::filesystem::create_directories(scan_root / "projects");
        std::filesystem::create_directories(scan_root / "nested");
        Stratium::Editor::Detail::project_entry first;
        check(library.create(
                  scan_root, "First", first, error),
              "first scan candidate should be created");
        Stratium::Editor::Detail::project_entry deep;
        check(library.create(
                  scan_root / "nested", "Deep", deep, error),
              "nested project candidate should be created");
        Stratium::Editor::Detail::project_library scan_library{
            directory.path() / "scan-library.json"};
        check(scan_library.load(error), "scan library should load");
        std::size_t count = 0;
        check(scan_library.scan_folder(scan_root, count, error) && count == 1,
              "folder scan should inspect only direct project directories");
        check(scan_library.projects().size() == 1 &&
                  scan_library.projects().front().path == first.path,
              "nested directories should not be recursively discovered");
    }

    void test_failed_existing_import_preserves_in_memory_entry()
    {
        test_directory directory;
        const auto library_path = directory.path() / "projects.json";
        Stratium::Editor::Detail::project_library library{library_path};
        std::string error;
        check(library.load(error), "new project library should load");
        Stratium::Editor::Detail::project_entry project;
        check(library.create(
                  directory.path(), "Original", project, error),
              "project should be created before failed import");

        const auto backup_path = directory.path() / "projects.backup";
        std::filesystem::rename(library_path, backup_path);
        check(std::filesystem::create_directory(library_path),
              "library path should become a directory to force save failure");
        auto output = project;
        check(!library.import_project(
                  project.path, "Unsaved rename", output, error),
              "existing project import should fail when library cannot be saved");
        check(library.projects().size() == 1 &&
                  library.projects().front().display_name == "Original" &&
                  output.display_name == "Original",
              "failed import must not change in-memory or output metadata");
    }

    void test_unsupported_library_version_is_transactional()
    {
        test_directory directory;
        const auto library_path = directory.path() / "projects.json";
        Stratium::Editor::Detail::project_library library{library_path};
        std::string error;
        check(library.load(error), "new project library should load");
        Stratium::Editor::Detail::project_entry project;
        check(library.create(
                  directory.path(), "Keep Me", project, error),
              "valid project should be added before malformed reload");
        {
            std::ofstream file(library_path, std::ios::binary | std::ios::trunc);
            file << R"({"format":"stratium.project-library","version":2,"projects":[]})";
            check(static_cast<bool>(file),
                  "unsupported-version fixture should be written");
        }
        check(!library.load(error) && library.projects().size() == 1 &&
                  library.projects().front().path == project.path,
              "unsupported versions must fail without replacing in-memory entries");
    }

} // namespace

int main()
{
    test_create_import_metadata_operations_and_non_destructive_remove();
    test_import_validation_and_shallow_folder_scan();
    test_failed_existing_import_preserves_in_memory_entry();
    test_unsupported_library_version_is_transactional();
    std::cout << "Editor project library tests passed.\n";
    return EXIT_SUCCESS;
}
