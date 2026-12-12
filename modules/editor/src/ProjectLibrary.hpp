#pragma once

#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>

namespace Stratium::Editor::Detail {

    struct project_entry {
        std::filesystem::path path;
        std::string display_name;
        bool favorite = false;
        std::int64_t last_opened = 0;
    };

    class project_library {
    public:
        explicit project_library(std::filesystem::path library_file);

        bool load(std::string& error);
        bool save(std::string& error) const;
        bool create(
            const std::filesystem::path& parent_directory,
            std::string display_name, project_entry& entry,
            std::string& error);
        bool import_project(
            const std::filesystem::path& project_directory,
            std::string display_name, project_entry& entry,
            std::string& error);
        bool rename_project(
            const std::filesystem::path& project_directory,
            std::string display_name, std::string& error);
        bool set_favorite(
            const std::filesystem::path& project_directory, bool favorite,
            std::string& error);
        bool mark_opened(
            const std::filesystem::path& project_directory,
            std::string& error);
        bool remove_project(
            const std::filesystem::path& project_directory,
            std::string& error);
        bool scan_folder(
            const std::filesystem::path& selected_folder,
            std::size_t& imported_count, std::string& error);

        const std::vector<project_entry>& projects() const noexcept;

    private:
        std::filesystem::path m_library_file;
        std::vector<project_entry> m_projects;
    };

    bool validate_project(
        const std::filesystem::path& project_directory,
        std::filesystem::path& normalized_directory,
        std::string& display_name, std::string& error);

} // namespace Stratium::Editor::Detail
