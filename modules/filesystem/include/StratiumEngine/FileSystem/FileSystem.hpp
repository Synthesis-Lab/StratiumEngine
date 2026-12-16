#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Stratium::FileSystem {

    struct directory_entry {
        std::filesystem::path relative_path;
        std::string name;
        bool is_directory = false;
        bool is_regular_file = false;
        std::uintmax_t size = 0;
    };

    class file_system {
    public:
        bool initialize(
            std::filesystem::path root_directory, std::string& error);
        const std::filesystem::path& root_directory() const noexcept;

        bool list_directory(
            const std::filesystem::path& relative_directory,
            std::vector<directory_entry>& entries,
            std::string& error) const;
        bool read_text(
            const std::filesystem::path& relative_path,
            std::string& contents, std::string& error) const;
        bool write_text(
            const std::filesystem::path& relative_path,
            std::string_view contents, std::string& error) const;
        bool create_directory(
            const std::filesystem::path& relative_path,
            std::string& error) const;
        bool rename(
            const std::filesystem::path& relative_path,
            const std::filesystem::path& new_relative_path,
            std::string& error) const;
        bool copy(
            const std::filesystem::path& relative_path,
            const std::filesystem::path& new_relative_path,
            std::string& error) const;
        bool remove(
            const std::filesystem::path& relative_path,
            std::string& error) const;
        bool remove_recursive(
            const std::filesystem::path& relative_path,
            std::string& error) const;

    private:
        bool resolve_path(
            const std::filesystem::path& relative_path,
            std::filesystem::path& absolute_path,
            std::string& error) const;

        std::filesystem::path m_root_directory;
    };

} // namespace Stratium::FileSystem
