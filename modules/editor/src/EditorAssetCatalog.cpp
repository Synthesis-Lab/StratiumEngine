#include "EditorAssetCatalog.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cctype>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <sstream>
#include <string>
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

        constexpr std::string_view CatalogHeader = "STRATIUM_ASSET_CATALOG 1";
        constexpr std::string_view CatalogFormat = "stratium.asset_catalog";
        constexpr std::size_t MaximumCatalogEntries = 100000;
        constexpr std::uintmax_t MaximumCatalogBytes = 32u * 1024u * 1024u;
        using Json = nlohmann::json;

        bool IsJsonInteger(const Json& value)
        {
            return value.is_number_integer() || value.is_number_unsigned();
        }

        AssetKind GetAssetKind(std::string_view path)
        {
            const auto separator = path.find_last_of('.');
            const auto directory_separator = path.find_last_of('/');
            if (separator == std::string_view::npos ||
                (directory_separator != std::string_view::npos &&
                 separator < directory_separator)) {
                return AssetKind::Unsupported;
            }
            std::string extension{path.substr(separator)};
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (extension == ".png" || extension == ".jpg" ||
                extension == ".jpeg" || extension == ".ktx2") {
                return AssetKind::Image;
            }
            if (extension == ".glb") {
                return AssetKind::GltfBinary;
            }
            if (extension == ".obj") {
                return AssetKind::ObjModel;
            }
            if (extension == ".mtl") {
                return AssetKind::ObjMaterialLibrary;
            }
            if (extension == ".ttf") {
                return AssetKind::TrueTypeFont;
            }
            if (extension == ".lua") {
                return AssetKind::LuaScript;
            }
            if (extension == ".wav" || extension == ".ogg") {
                return AssetKind::Audio;
            }
            if (extension == ".json") {
                return AssetKind::JsonData;
            }
            if (extension == ".stratium") {
                return AssetKind::Scene;
            }
            return AssetKind::Unsupported;
        }

        bool IsSafeRelativePath(std::string_view path)
        {
            if (path.empty() || path.front() == '/' ||
                path.find('\\') != std::string_view::npos) {
                return false;
            }
            const std::filesystem::path candidate{std::string{path}};
            if (candidate.is_absolute() || candidate.has_root_name()) {
                return false;
            }
            for (const auto& component : candidate) {
                if (component == "." || component == ".." ||
                    component.empty()) {
                    return false;
                }
            }
            return true;
        }

        std::string EncodePath(std::string_view path)
        {
            constexpr char Hex[] = "0123456789ABCDEF";
            std::string encoded;
            encoded.reserve(path.size() * 2);
            for (const unsigned char character : path) {
                encoded.push_back(Hex[character >> 4]);
                encoded.push_back(Hex[character & 0x0F]);
            }
            return encoded;
        }

        bool DecodePath(std::string_view encoded, std::string& path)
        {
            if (encoded.empty() || encoded.size() % 2 != 0) {
                return false;
            }
            const auto hex_value = [](char character) -> int {
                if (character >= '0' && character <= '9') {
                    return character - '0';
                }
                if (character >= 'A' && character <= 'F') {
                    return character - 'A' + 10;
                }
                if (character >= 'a' && character <= 'f') {
                    return character - 'a' + 10;
                }
                return -1;
            };
            path.clear();
            path.reserve(encoded.size() / 2);
            for (std::size_t index = 0; index < encoded.size(); index += 2) {
                const int high = hex_value(encoded[index]);
                const int low = hex_value(encoded[index + 1]);
                if (high < 0 || low < 0) {
                    return false;
                }
                path.push_back(static_cast<char>((high << 4) | low));
            }
            return IsSafeRelativePath(path);
        }

        template<typename Integer>
        bool ParseInteger(std::string_view text, Integer& value)
        {
            if (text.empty()) {
                return false;
            }
            const auto result =
                std::from_chars(text.data(), text.data() + text.size(), value);
            return result.ec == std::errc{} &&
                   result.ptr == text.data() + text.size();
        }

        bool ReadJsonCatalog(
            std::string_view contents,
            std::map<std::string, AssetCatalogEntry>& entries,
            std::string& error)
        {
            Json document;
            try {
                document = Json::parse(contents);
            } catch (const Json::parse_error& exception) {
                error = std::string{"Invalid JSON asset catalog: "} +
                        exception.what();
                return false;
            }
            try {
                if (!document.is_object() ||
                    document.at("format") != std::string{CatalogFormat}) {
                    error = "Asset catalog JSON format identifier is invalid.";
                    return false;
                }
                const auto& version = document.at("version");
                if (!IsJsonInteger(version) ||
                    (version.is_number_unsigned()
                         ? version.get<std::uint64_t>() != 1
                         : version.get<std::int64_t>() != 1)) {
                    error = "Unsupported asset catalog JSON version.";
                    return false;
                }
                const auto& serialized_entries = document.at("entries");
                if (!serialized_entries.is_array() ||
                    serialized_entries.size() > MaximumCatalogEntries) {
                    error = "Asset catalog entries must be an array within the supported limit.";
                    return false;
                }
                for (std::size_t index = 0;
                     index < serialized_entries.size(); ++index) {
                    const auto& serialized_entry = serialized_entries[index];
                    if (!serialized_entry.is_object()) {
                        error = "Asset catalog entry " + std::to_string(index) +
                                " must be an object.";
                        return false;
                    }
                    AssetCatalogEntry entry;
                    const auto& path = serialized_entry.at("path");
                    if (!path.is_string()) {
                        error = "Asset catalog entry path must be a string.";
                        return false;
                    }
                    entry.relative_path = path.get<std::string>();
                    if (!IsSafeRelativePath(entry.relative_path)) {
                        error = "Asset catalog contains an unsafe relative path.";
                        return false;
                    }

                    const auto& size = serialized_entry.at("size_bytes");
                    if (size.is_number_unsigned()) {
                        entry.size_bytes = size.get<std::uintmax_t>();
                    } else if (size.is_number_integer()) {
                        const auto signed_size = size.get<std::int64_t>();
                        if (signed_size < 0) {
                            error = "Asset catalog size cannot be negative.";
                            return false;
                        }
                        entry.size_bytes =
                            static_cast<std::uintmax_t>(signed_size);
                    } else {
                        error = "Asset catalog size must be a non-negative integer.";
                        return false;
                    }

                    const auto& write_time =
                        serialized_entry.at("last_write_time_ticks");
                    if (!IsJsonInteger(write_time)) {
                        error = "Asset catalog modification time must be an integer.";
                        return false;
                    }
                    if (write_time.is_number_unsigned()) {
                        const auto unsigned_time =
                            write_time.get<std::uint64_t>();
                        if (unsigned_time > static_cast<std::uint64_t>(
                                std::numeric_limits<std::int64_t>::max())) {
                            error = "Asset catalog modification time is out of range.";
                            return false;
                        }
                        entry.last_write_time_ticks =
                            static_cast<std::int64_t>(unsigned_time);
                    } else {
                        entry.last_write_time_ticks =
                            write_time.get<std::int64_t>();
                    }
                    entry.asset_id = "assets/" + entry.relative_path;
                    entry.kind = GetAssetKind(entry.relative_path);
                    entry.change = AssetChange::Unchanged;
                    if (!entries.emplace(
                            entry.relative_path, std::move(entry)).second) {
                        error = "Asset catalog contains a duplicate path.";
                        return false;
                    }
                }
                error.clear();
                return true;
            } catch (const Json::exception& exception) {
                error = std::string{"Invalid asset catalog JSON structure: "} +
                        exception.what();
                return false;
            }
        }

        bool ReadCatalog(
            const std::filesystem::path& path,
            std::map<std::string, AssetCatalogEntry>& entries,
            std::string& error)
        {
            std::error_code filesystem_error;
            const bool exists = std::filesystem::exists(path, filesystem_error);
            if (filesystem_error) {
                error = "Could not inspect asset catalog: " +
                        filesystem_error.message();
                return false;
            }
            if (!exists) {
                return true;
            }
            const auto file_size =
                std::filesystem::file_size(path, filesystem_error);
            if (filesystem_error) {
                error = "Could not read asset catalog size: " +
                        filesystem_error.message();
                return false;
            }
            if (file_size > MaximumCatalogBytes) {
                error = "Asset catalog exceeds the 32 MiB safety limit.";
                return false;
            }

            std::ifstream file(path, std::ios::binary);
            if (!file) {
                error = "Could not open asset catalog.";
                return false;
            }
            const std::string contents{
                std::istreambuf_iterator<char>{file},
                std::istreambuf_iterator<char>{}};
            if (file.bad()) {
                error = "Could not finish reading the asset catalog.";
                return false;
            }
            const auto first_content = contents.find_first_not_of(" \t\n\r");
            if (first_content != std::string::npos &&
                contents[first_content] == '{') {
                return ReadJsonCatalog(contents, entries, error);
            }

            std::istringstream input{contents};
            std::string line;
            if (!input || !std::getline(input, line) || line != CatalogHeader) {
                error = "Asset catalog has an invalid or unsupported header.";
                return false;
            }
            if (!std::getline(input, line)) {
                error = "Asset catalog is missing its entry count.";
                return false;
            }
            std::size_t count = 0;
            if (!ParseInteger(std::string_view{line}, count) ||
                count > MaximumCatalogEntries) {
                error = "Asset catalog has an invalid entry count.";
                return false;
            }

            for (std::size_t index = 0; index < count; ++index) {
                if (!std::getline(input, line)) {
                    error = "Asset catalog ended before all entries were read.";
                    return false;
                }
                const auto first_tab = line.find('\t');
                const auto second_tab =
                    first_tab == std::string::npos
                        ? std::string::npos
                        : line.find('\t', first_tab + 1);
                if (first_tab == std::string::npos ||
                    second_tab == std::string::npos ||
                    line.find('\t', second_tab + 1) != std::string::npos) {
                    error = "Asset catalog contains a malformed entry.";
                    return false;
                }

                AssetCatalogEntry entry;
                const auto encoded_path =
                    std::string_view{line}.substr(0, first_tab);
                const auto size_text = std::string_view{line}.substr(
                    first_tab + 1, second_tab - first_tab - 1);
                const auto time_text =
                    std::string_view{line}.substr(second_tab + 1);
                if (!DecodePath(encoded_path, entry.relative_path) ||
                    !ParseInteger(size_text, entry.size_bytes) ||
                    !ParseInteger(time_text, entry.last_write_time_ticks)) {
                    error = "Asset catalog contains invalid entry metadata.";
                    return false;
                }
                entry.asset_id = "assets/" + entry.relative_path;
                entry.kind = GetAssetKind(entry.relative_path);
                entry.change = AssetChange::Unchanged;
                if (!entries.emplace(entry.relative_path, std::move(entry)).second) {
                    error = "Asset catalog contains a duplicate path.";
                    return false;
                }
            }

            while (std::getline(input, line)) {
                if (!line.empty()) {
                    error = "Asset catalog contains unexpected trailing data.";
                    return false;
                }
            }
            if (input.bad()) {
                error = "Could not finish reading the asset catalog.";
                return false;
            }
            return true;
        }

        bool WriteCatalogAtomically(
            const std::filesystem::path& path,
            const std::map<std::string, AssetCatalogEntry>& entries,
            std::string& error)
        {
            std::error_code filesystem_error;
            std::filesystem::create_directories(path.parent_path(), filesystem_error);
            if (filesystem_error) {
                error = "Could not create asset catalog directory: " +
                        filesystem_error.message();
                return false;
            }

            auto temporary_path = path;
            temporary_path += ".tmp";
            Json document{
                {"format", CatalogFormat},
                {"version", 1},
                {"entries", Json::array()}};
            for (const auto& [relative_path, entry] : entries) {
                document["entries"].push_back({
                    {"path", relative_path},
                    {"size_bytes", entry.size_bytes},
                    {"last_write_time_ticks", entry.last_write_time_ticks}});
            }
            std::string serialized;
            try {
                serialized = document.dump(2) + '\n';
            } catch (const Json::exception& exception) {
                error = std::string{"Could not serialize asset catalog JSON: "} +
                        exception.what();
                return false;
            }
            if (serialized.size() > MaximumCatalogBytes) {
                error = "Serialized asset catalog exceeds the 32 MiB safety limit.";
                return false;
            }
            {
                std::ofstream output(
                    temporary_path, std::ios::binary | std::ios::trunc);
                if (!output) {
                    error = "Could not create temporary asset catalog.";
                    return false;
                }
                output.write(
                    serialized.data(),
                    static_cast<std::streamsize>(serialized.size()));
                output.flush();
                if (!output) {
                    error = "Could not write temporary asset catalog.";
                    return false;
                }
            }

#ifdef _WIN32
            if (!MoveFileExW(
                    temporary_path.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                error = "Could not atomically replace asset catalog (Windows error " +
                        std::to_string(GetLastError()) + ").";
                return false;
            }
#else
            std::filesystem::rename(temporary_path, path, filesystem_error);
            if (filesystem_error) {
                error = "Could not atomically replace asset catalog: " +
                        filesystem_error.message();
                return false;
            }
#endif
            return true;
        }

        bool GetEntryMetadata(
            const std::filesystem::directory_entry& filesystem_entry,
            AssetCatalogEntry& entry, std::string& error)
        {
            std::error_code filesystem_error;
            entry.size_bytes = filesystem_entry.file_size(filesystem_error);
            if (filesystem_error) {
                error = "Could not read asset size: " +
                        filesystem_error.message();
                return false;
            }
            const auto write_time =
                filesystem_entry.last_write_time(filesystem_error);
            if (filesystem_error) {
                error = "Could not read asset modification time: " +
                        filesystem_error.message();
                return false;
            }
            entry.last_write_time_ticks =
                static_cast<std::int64_t>(write_time.time_since_epoch().count());
            return true;
        }

    } // namespace

    bool EditorAssetCatalog::Refresh(
        const std::filesystem::path& asset_root,
        const std::filesystem::path& catalog_path, std::string& error)
    {
        error.clear();
        std::map<std::string, AssetCatalogEntry> previous;
        if (!ReadCatalog(catalog_path, previous, error)) {
            return false;
        }

        std::error_code filesystem_error;
        const auto canonical_root =
            std::filesystem::weakly_canonical(asset_root, filesystem_error);
        if (filesystem_error) {
            error = "Could not resolve project asset root: " +
                    filesystem_error.message();
            return false;
        }
        if (!std::filesystem::is_directory(canonical_root, filesystem_error) ||
            filesystem_error) {
            error = filesystem_error
                ? "Could not inspect project asset root: " +
                      filesystem_error.message()
                : "Project asset root is not a directory.";
            return false;
        }

        std::map<std::string, AssetCatalogEntry> current;
        std::filesystem::recursive_directory_iterator iterator{
            canonical_root, filesystem_error};
        const std::filesystem::recursive_directory_iterator end;
        for (; !filesystem_error && iterator != end;
             iterator.increment(filesystem_error)) {
            const auto& filesystem_entry = *iterator;
            std::error_code entry_error;
            const auto status = filesystem_entry.symlink_status(entry_error);
            if (entry_error) {
                error = "Could not inspect asset entry: " +
                        entry_error.message();
                return false;
            }
            if (std::filesystem::is_symlink(status) ||
                !std::filesystem::is_regular_file(status)) {
                continue;
            }

            auto relative_path =
                filesystem_entry.path().lexically_relative(canonical_root)
                    .generic_string();
            if (!IsSafeRelativePath(relative_path)) {
                error = "Asset scan produced an invalid relative path.";
                return false;
            }
            AssetCatalogEntry entry;
            entry.relative_path = std::move(relative_path);
            entry.asset_id = "assets/" + entry.relative_path;
            entry.kind = GetAssetKind(entry.relative_path);
            if (!GetEntryMetadata(filesystem_entry, entry, error)) {
                return false;
            }

            const auto previous_entry = previous.find(entry.relative_path);
            if (previous_entry == previous.end()) {
                entry.change = AssetChange::Added;
            } else if (previous_entry->second.size_bytes != entry.size_bytes ||
                       previous_entry->second.last_write_time_ticks !=
                           entry.last_write_time_ticks) {
                entry.change = AssetChange::Modified;
            } else {
                entry.change = AssetChange::Unchanged;
            }
            current.emplace(entry.relative_path, std::move(entry));
        }
        if (filesystem_error) {
            error = "Could not scan project assets: " +
                    filesystem_error.message();
            return false;
        }
        if (current.size() > MaximumCatalogEntries) {
            error = "Project asset count exceeds the 100000 entry safety limit.";
            return false;
        }

        std::vector<AssetCatalogEntry> refreshed_entries;
        std::vector<AssetCatalogEntry> refreshed_changes;
        refreshed_entries.reserve(current.size());
        for (auto& [relative_path, entry] : current) {
            (void)relative_path;
            if (entry.change != AssetChange::Unchanged) {
                refreshed_changes.push_back(entry);
            }
            refreshed_entries.push_back(entry);
        }
        for (const auto& [relative_path, previous_entry] : previous) {
            if (current.contains(relative_path)) {
                continue;
            }
            auto removed = previous_entry;
            removed.change = AssetChange::Removed;
            refreshed_changes.push_back(std::move(removed));
        }
        std::sort(
            refreshed_changes.begin(), refreshed_changes.end(),
            [](const AssetCatalogEntry& left, const AssetCatalogEntry& right) {
                return left.relative_path < right.relative_path;
            });

        if (!WriteCatalogAtomically(catalog_path, current, error)) {
            return false;
        }
        m_entries = std::move(refreshed_entries);
        m_changes = std::move(refreshed_changes);
        return true;
    }

    const std::vector<AssetCatalogEntry>&
    EditorAssetCatalog::GetEntries() const noexcept
    {
        return m_entries;
    }

    const std::vector<AssetCatalogEntry>&
    EditorAssetCatalog::GetChanges() const noexcept
    {
        return m_changes;
    }

    const AssetCatalogEntry* EditorAssetCatalog::Find(
        std::string_view relative_path) const noexcept
    {
        const auto found = std::find_if(
            m_entries.begin(), m_entries.end(),
            [relative_path](const AssetCatalogEntry& entry) {
                return entry.relative_path == relative_path;
            });
        return found == m_entries.end() ? nullptr : &*found;
    }

    const char* GetAssetKindName(AssetKind kind) noexcept
    {
        switch (kind) {
        case AssetKind::Image:
            return "Image (PNG/JPEG/KTX2)";
        case AssetKind::GltfBinary:
            return "glTF 2.0 binary model";
        case AssetKind::ObjModel:
            return "Wavefront OBJ model";
        case AssetKind::ObjMaterialLibrary:
            return "Wavefront MTL material library";
        case AssetKind::TrueTypeFont:
            return "TrueType font";
        case AssetKind::LuaScript:
            return "Lua script";
        case AssetKind::Audio:
            return "Audio (WAV/OGG Vorbis)";
        case AssetKind::JsonData:
            return "JSON data";
        case AssetKind::Scene:
            return "Scene";
        case AssetKind::Unsupported:
            return "Unsupported file type";
        }
        return "Unsupported file type";
    }

    const char* GetAssetChangeName(AssetChange change) noexcept
    {
        switch (change) {
        case AssetChange::Added:
            return "Added since last catalog scan";
        case AssetChange::Modified:
            return "Modified since last catalog scan";
        case AssetChange::Unchanged:
            return "Unchanged";
        case AssetChange::Removed:
            return "Removed since last catalog scan";
        }
        return "Unknown";
    }

} // namespace Stratium::Editor::Detail
