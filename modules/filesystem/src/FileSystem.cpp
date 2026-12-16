#include "StratiumEngine/FileSystem/FileSystem.hpp"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iterator>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Stratium::FileSystem {
    namespace {

        bool path_is_within(
            const std::filesystem::path& root,
            const std::filesystem::path& candidate)
        {
            const auto relative = candidate.lexically_relative(root);
            if (relative.empty()) {
                return candidate == root;
            }
            return !relative.is_absolute() && *relative.begin() != "..";
        }

        bool is_safe_relative_path(
            const std::filesystem::path& path)
        {
            if (path.is_absolute() || path.has_root_name() ||
                path.has_root_directory()) {
                return false;
            }
            return std::none_of(
                path.begin(), path.end(),
                [](const auto& component) {
                    return component == "..";
                });
        }

        bool copy_entry(
                const std::filesystem::path& source,
                const std::filesystem::path& destination, std::string& error)
        {
                std::error_code filesystem_error;
                const auto status = std::filesystem::symlink_status(
                    source, filesystem_error);
                if (filesystem_error) {
                    error = "Could not inspect source entry: " +
                            filesystem_error.message();
                    return false;
                }
                if (std::filesystem::is_symlink(status)) {
                    error = "Symbolic links cannot be copied.";
                    return false;
                }
                if (std::filesystem::is_regular_file(status)) {
                    if (!std::filesystem::copy_file(
                            source, destination,
                            std::filesystem::copy_options::none,
                            filesystem_error) ||
                        filesystem_error) {
                        error = "Could not copy file: " +
                                filesystem_error.message();
                        return false;
                    }
                    return true;
                }
                if (!std::filesystem::is_directory(status)) {
                    error = "Only files and directories can be copied.";
                    return false;
                }
                if (!std::filesystem::create_directory(
                        destination, filesystem_error) ||
                    filesystem_error) {
                    error = "Could not create copied directory: " +
                            filesystem_error.message();
                    return false;
                }
                for (std::filesystem::directory_iterator iterator(
                         source, filesystem_error),
                     end;
                     !filesystem_error && iterator != end;
                     iterator.increment(filesystem_error)) {
                    if (!copy_entry(
                            iterator->path(),
                            destination / iterator->path().filename(), error)) {
                        return false;
                    }
                }
                if (filesystem_error) {
                    error = "Could not read source directory: " +
                            filesystem_error.message();
                    return false;
                }
                return true;
        }

    } // namespace

    bool file_system::initialize(
        std::filesystem::path root_directory, std::string& error)
    {
        std::error_code filesystem_error;
        std::filesystem::create_directories(root_directory, filesystem_error);
        if (filesystem_error) {
            error = "Could not create file-system root: " +
                    filesystem_error.message();
            return false;
        }
        auto canonical_root =
            std::filesystem::canonical(root_directory, filesystem_error);
        if (filesystem_error ||
            !std::filesystem::is_directory(canonical_root, filesystem_error) ||
            filesystem_error) {
            error = "File-system root is not an accessible directory.";
            return false;
        }
        m_root_directory = std::move(canonical_root);
        error.clear();
        return true;
    }

    const std::filesystem::path& file_system::root_directory() const noexcept
    {
        return m_root_directory;
    }

    bool file_system::resolve_path(
        const std::filesystem::path& relative_path,
        std::filesystem::path& absolute_path, std::string& error) const
    {
        if (m_root_directory.empty()) {
            error = "File system has not been initialized.";
            return false;
        }
        if (!is_safe_relative_path(relative_path)) {
            error = "File-system paths must be relative and stay inside the root.";
            return false;
        }
        std::error_code filesystem_error;
        const auto resolved = std::filesystem::weakly_canonical(
            m_root_directory / relative_path, filesystem_error);
        if (filesystem_error) {
            error = "Could not resolve file-system path: " +
                    filesystem_error.message();
            return false;
        }
        if (!path_is_within(m_root_directory, resolved)) {
            error = "File-system path resolves outside the configured root.";
            return false;
        }
        absolute_path = resolved;
        error.clear();
        return true;
    }

    bool file_system::list_directory(
        const std::filesystem::path& relative_directory,
        std::vector<directory_entry>& entries, std::string& error) const
    {
        std::filesystem::path directory;
        if (!resolve_path(relative_directory, directory, error)) {
            return false;
        }
        std::error_code filesystem_error;
        if (!std::filesystem::is_directory(directory, filesystem_error) ||
            filesystem_error) {
            error = "File-system path is not a readable directory.";
            return false;
        }

        std::vector<directory_entry> result;
        for (std::filesystem::directory_iterator iterator(
                 directory, std::filesystem::directory_options::skip_permission_denied,
                 filesystem_error),
             end;
             !filesystem_error && iterator != end;
             iterator.increment(filesystem_error)) {
            std::error_code entry_error;
            const auto status = iterator->symlink_status(entry_error);
            if (entry_error) {
                error = "Could not inspect directory entry: " +
                        entry_error.message();
                return false;
            }
            directory_entry entry;
            entry.relative_path =
                iterator->path().lexically_relative(m_root_directory);
            entry.name = iterator->path().filename().string();
            entry.is_directory = std::filesystem::is_directory(status);
            entry.is_regular_file = std::filesystem::is_regular_file(status);
            if (entry.is_regular_file) {
                entry.size = iterator->file_size(entry_error);
                if (entry_error) {
                    error = "Could not read file size: " + entry_error.message();
                    return false;
                }
            }
            result.push_back(std::move(entry));
        }
        if (filesystem_error) {
            error = "Could not list directory: " + filesystem_error.message();
            return false;
        }
        std::sort(
            result.begin(), result.end(),
            [](const directory_entry& left, const directory_entry& right) {
                if (left.is_directory != right.is_directory) {
                    return left.is_directory;
                }
                return left.name < right.name;
            });
        entries = std::move(result);
        error.clear();
        return true;
    }

    bool file_system::read_text(
        const std::filesystem::path& relative_path,
        std::string& contents, std::string& error) const
    {
        std::filesystem::path path;
        if (!resolve_path(relative_path, path, error)) {
            return false;
        }
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            error = "Could not open file for reading: " + path.string();
            return false;
        }
        std::string result{
            std::istreambuf_iterator<char>{file},
            std::istreambuf_iterator<char>{}};
        if (file.bad()) {
            error = "Could not read file completely: " + path.string();
            return false;
        }
        contents = std::move(result);
        error.clear();
        return true;
    }

    bool file_system::write_text(
        const std::filesystem::path& relative_path,
        std::string_view contents, std::string& error) const
    {
        std::filesystem::path path;
        if (!resolve_path(relative_path, path, error)) {
            return false;
        }
        if (path == m_root_directory) {
            error = "A file path must name a file inside the file-system root.";
            return false;
        }
        std::error_code filesystem_error;
        std::filesystem::create_directories(path.parent_path(), filesystem_error);
        if (filesystem_error) {
            error = "Could not create parent directory: " +
                    filesystem_error.message();
            return false;
        }
        static std::atomic_uint64_t sequence{0};
        auto temporary = path;
        temporary += ".tmp-" +
                     std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) {
            error = "Could not create temporary file: " + temporary.string();
            return false;
        }
        file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        file.flush();
        if (!file) {
            error = "Could not write file completely: " + path.string();
            file.close();
            std::filesystem::remove(temporary, filesystem_error);
            return false;
        }
        file.close();
        if (!file) {
            error = "Could not close temporary file: " + temporary.string();
            std::filesystem::remove(temporary, filesystem_error);
            return false;
        }
#ifdef _WIN32
        if (!MoveFileExW(
                temporary.c_str(), path.c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            error = "Could not replace file (Windows error " +
                    std::to_string(GetLastError()) + ").";
            std::filesystem::remove(temporary, filesystem_error);
            return false;
        }
#else
        std::filesystem::rename(temporary, path, filesystem_error);
        if (filesystem_error) {
            error = "Could not replace file: " + filesystem_error.message();
            std::filesystem::remove(temporary, filesystem_error);
            return false;
        }
#endif
        error.clear();
        return true;
    }

    bool file_system::create_directory(
        const std::filesystem::path& relative_path, std::string& error) const
    {
        std::filesystem::path path;
        if (!resolve_path(relative_path, path, error)) {
            return false;
        }
        std::error_code filesystem_error;
        const bool exists = std::filesystem::exists(path, filesystem_error);
        if (filesystem_error) {
            error = "Could not inspect directory path: " +
                    filesystem_error.message();
            return false;
        }
        if (exists) {
            error = "File-system entry already exists.";
            return false;
        }
        if (!std::filesystem::create_directories(path, filesystem_error) ||
            filesystem_error) {
            error = "Could not create directory: " + filesystem_error.message();
            return false;
        }
        error.clear();
        return true;
    }

    bool file_system::rename(
        const std::filesystem::path& relative_path,
        const std::filesystem::path& new_relative_path,
        std::string& error) const
    {
        std::filesystem::path source;
        std::filesystem::path destination;
        if (!resolve_path(relative_path, source, error) ||
            !resolve_path(new_relative_path, destination, error)) {
            return false;
        }
        std::error_code filesystem_error;
        std::filesystem::rename(source, destination, filesystem_error);
        if (filesystem_error) {
            error = "Could not rename entry: " + filesystem_error.message();
            return false;
        }
        error.clear();
        return true;
    }

    bool file_system::copy(
        const std::filesystem::path& relative_path,
        const std::filesystem::path& new_relative_path,
        std::string& error) const
    {
        std::filesystem::path source;
        std::filesystem::path destination;
        if (!resolve_path(relative_path, source, error) ||
            !resolve_path(new_relative_path, destination, error)) {
            return false;
        }
        if (source == m_root_directory || destination == m_root_directory) {
            error = "The file-system root cannot be copied.";
            return false;
        }
        if (source == destination || path_is_within(source, destination)) {
            error = "A directory cannot be copied into itself or a child directory.";
            return false;
        }
        std::error_code filesystem_error;
        if (std::filesystem::exists(destination, filesystem_error)) {
            error = "Copy destination already exists.";
            return false;
        }
        if (filesystem_error) {
            error = "Could not inspect copy destination: " +
                    filesystem_error.message();
            return false;
        }
        if (!copy_entry(source, destination, error)) {
            std::error_code cleanup_error;
            std::filesystem::remove_all(destination, cleanup_error);
            if (cleanup_error) {
                error += " Partial copy cleanup failed: " +
                         cleanup_error.message();
            }
            return false;
        }
        error.clear();
        return true;
    }

    bool file_system::remove(
        const std::filesystem::path& relative_path, std::string& error) const
    {
        std::filesystem::path path;
        if (!resolve_path(relative_path, path, error)) {
            return false;
        }
        if (path == m_root_directory) {
            error = "The file-system root cannot be removed.";
            return false;
        }
        std::error_code filesystem_error;
        if (!std::filesystem::remove(path, filesystem_error) ||
            filesystem_error) {
            error = filesystem_error
                ? "Could not remove entry: " + filesystem_error.message()
                : "File-system entry does not exist or is not empty.";
            return false;
        }
        error.clear();
        return true;
    }

    bool file_system::remove_recursive(
        const std::filesystem::path& relative_path, std::string& error) const
    {
        std::filesystem::path path;
        if (!resolve_path(relative_path, path, error)) {
            return false;
        }
        if (path == m_root_directory) {
            error = "The file-system root cannot be removed.";
            return false;
        }
        const auto requested_path = m_root_directory / relative_path;
        std::error_code filesystem_error;
        const auto requested_status =
            std::filesystem::symlink_status(requested_path, filesystem_error);
        if (filesystem_error) {
            error = "Could not inspect entry to remove: " +
                    filesystem_error.message();
            return false;
        }
        const auto remove_target = std::filesystem::is_symlink(requested_status)
            ? requested_path
            : path;
        std::filesystem::remove_all(remove_target, filesystem_error);
        if (filesystem_error) {
            error = "Could not remove entry: " + filesystem_error.message();
            return false;
        }
        error.clear();
        return true;
    }

} // namespace Stratium::FileSystem
