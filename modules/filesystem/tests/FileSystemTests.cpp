#include "StratiumEngine/FileSystem/FileSystem.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

    void check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    class temporary_directory {
    public:
        temporary_directory()
        {
            const auto stamp =
                std::chrono::steady_clock::now().time_since_epoch().count();
            m_path = std::filesystem::temp_directory_path() /
                     ("stratium-filesystem-test-" + std::to_string(stamp));
            check(std::filesystem::create_directory(m_path),
                  "temporary root should be created");
        }

        ~temporary_directory()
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

    void test_rooted_file_operations()
    {
        temporary_directory directory;
        Stratium::FileSystem::file_system file_system;
        std::string error;
        check(file_system.initialize(directory.path() / "project", error),
              "filesystem should initialize a project root");
        check(file_system.create_directory("assets/scripts", error),
              "filesystem should create nested directories");
        check(file_system.write_text("assets/scripts/main.lua", "return 1\n", error),
              "filesystem should write text atomically");
        check(file_system.write_text("assets/scripts/main.lua", "return 2\n", error),
              "filesystem should atomically replace an existing file");

        std::string contents;
        check(file_system.read_text("assets/scripts/main.lua", contents, error) &&
                  contents == "return 2\n",
              "filesystem should read the latest text contents");
        std::vector<Stratium::FileSystem::directory_entry> entries;
        check(file_system.list_directory("assets/scripts", entries, error) &&
                  entries.size() == 1 && entries.front().is_regular_file &&
                  entries.front().size == contents.size(),
              "directory listings should return project-relative metadata");
        check(file_system.rename(
                  "assets/scripts/main.lua", "assets/scripts/player.lua", error),
              "filesystem should rename entries under its root");
        check(file_system.remove("assets/scripts/player.lua", error),
              "filesystem should remove a file under its root");
    }

    void test_copy_and_recursive_remove()
    {
        temporary_directory directory;
        Stratium::FileSystem::file_system file_system;
        std::string error;
        check(file_system.initialize(directory.path() / "project", error),
              "filesystem should initialize before copy tests");
        check(file_system.create_directory("assets/source/nested", error),
              "filesystem should create a nested copy source");
        {
            std::ofstream file(
                file_system.root_directory() / "assets/source/nested/data.bin",
                std::ios::binary);
            const char bytes[]{'\0', '\x12', '\xFF'};
            file.write(bytes, sizeof(bytes));
            check(static_cast<bool>(file), "binary source should be writable");
        }
        check(file_system.copy("assets/source", "assets/copy", error),
              "filesystem should copy nested directories and binary files");
        std::ifstream copied(
            file_system.root_directory() / "assets/copy/nested/data.bin",
            std::ios::binary);
        const std::string bytes{
            std::istreambuf_iterator<char>{copied},
            std::istreambuf_iterator<char>{}};
        check(bytes == std::string{"\0\x12\xFF", 3},
              "directory copy should preserve binary file contents");
        copied.close();
        check(!file_system.copy("assets/source", "assets/source/child", error),
              "copying a directory into itself must be rejected");
        check(!file_system.copy("assets/source", "assets/copy", error),
              "copying over an existing entry must be rejected");
        const bool removed =
            file_system.remove_recursive("assets/copy", error);
        if (!removed) {
            std::cerr << "remove_recursive error: " << error << '\n';
        }
        check(removed,
              "filesystem should recursively remove a copied directory");
        check(!std::filesystem::exists(
                  file_system.root_directory() / "assets/copy"),
              "recursive remove should remove the selected directory");
    }

    void test_escape_and_root_removal_are_rejected()
    {
        temporary_directory directory;
        const auto outside = directory.path() / "outside.txt";
        {
            std::ofstream file(outside);
            file << "preserve";
        }
        Stratium::FileSystem::file_system file_system;
        std::string error;
        check(file_system.initialize(directory.path() / "project", error),
              "filesystem should initialize before path validation");
        check(!file_system.write_text("../outside.txt", "overwrite", error),
              "parent traversal must be rejected");
        check(!file_system.remove(".", error),
              "filesystem root must not be removable");
        check(std::filesystem::exists(outside),
              "rejected traversal must leave outside files untouched");
    }

} // namespace

int main()
{
    test_rooted_file_operations();
    test_copy_and_recursive_remove();
    test_escape_and_root_removal_are_rejected();
    std::cout << "FileSystem tests passed.\n";
    return EXIT_SUCCESS;
}
