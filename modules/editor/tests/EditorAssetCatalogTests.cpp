#include "EditorAssetCatalog.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

    using Stratium::Editor::Detail::AssetChange;
    using Stratium::Editor::Detail::AssetKind;
    using Stratium::Editor::Detail::EditorAssetCatalog;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void WriteFile(
        const std::filesystem::path& path, const std::string& contents)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        Check(static_cast<bool>(output), "fixture file should be writable");
    }

    std::string ReadFile(const std::filesystem::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>{input},
                std::istreambuf_iterator<char>{}};
    }

    std::filesystem::path MakeTemporaryDirectory()
    {
        static unsigned int sequence = 0;
        const auto directory =
            std::filesystem::temp_directory_path() /
            ("stratium-editor-asset-catalog-" +
             std::to_string(
                 std::chrono::steady_clock::now().time_since_epoch().count()) +
             "-" + std::to_string(++sequence));
        Check(
            std::filesystem::create_directories(directory),
            "temporary test directory should be unique");
        return directory;
    }

    void TestStablePathIdsAndMetadata()
    {
        const auto directory = MakeTemporaryDirectory();
        const auto asset_root = directory / "assets";
        const auto catalog_path = directory / ".stratium" / "asset_catalog.v1";
        WriteFile(asset_root / "folder name" / "Hero.PNG", "png");
        WriteFile(asset_root / "model.glb", "glb-data");
        WriteFile(asset_root / "notes.txt", "notes");

        EditorAssetCatalog catalog;
        std::string error;
        Check(catalog.Refresh(asset_root, catalog_path, error),
            "first catalog scan should succeed");
        Check(catalog.GetEntries().size() == 3,
            "catalog should index regular files recursively");
        Check(catalog.GetChanges().size() == 3,
            "initial scan should report all files as added");

        const auto* image = catalog.Find("folder name/Hero.PNG");
        Check(image != nullptr, "catalog should find a nested path");
        Check(image->asset_id == "assets/folder name/Hero.PNG",
            "catalog IDs should preserve the existing assets/ path format");
        Check(image->kind == AssetKind::Image,
            "asset type detection should be case-insensitive");
        Check(catalog.Find("notes.txt")->kind == AssetKind::Unsupported,
            "unknown file types should remain cataloged as unsupported");

        const auto persisted_catalog = ReadFile(catalog_path);
        EditorAssetCatalog reopened_catalog;
        Check(reopened_catalog.Refresh(asset_root, catalog_path, error),
            "catalog should load after reopening");
        Check(reopened_catalog.GetChanges().empty(),
            "unchanged files should not be reported as changes");
        Check(ReadFile(catalog_path) == persisted_catalog,
            "unchanged scans should preserve deterministic catalog bytes");

        std::filesystem::remove_all(directory);
    }

    void TestAddedModifiedAndRemovedFiles()
    {
        const auto directory = MakeTemporaryDirectory();
        const auto asset_root = directory / "assets";
        const auto catalog_path = directory / ".stratium" / "asset_catalog.v1";
        WriteFile(asset_root / "image.png", "one");
        WriteFile(asset_root / "remove.glb", "model");

        EditorAssetCatalog catalog;
        std::string error;
        Check(catalog.Refresh(asset_root, catalog_path, error),
            "baseline scan should succeed");

        WriteFile(asset_root / "image.png", "modified content");
        WriteFile(asset_root / "new.lua", "return true");
        std::filesystem::remove(asset_root / "remove.glb");
        Check(catalog.Refresh(asset_root, catalog_path, error),
            "change scan should succeed");
        Check(catalog.GetChanges().size() == 3,
            "scan should report added, modified, and removed files");

        const auto find_change = [&catalog](std::string_view path) {
            for (const auto& entry : catalog.GetChanges()) {
                if (entry.relative_path == path) {
                    return entry.change;
                }
            }
            return AssetChange::Unchanged;
        };
        Check(find_change("image.png") == AssetChange::Modified,
            "changed source metadata should be reported as modified");
        Check(find_change("new.lua") == AssetChange::Added,
            "new source should be reported as added");
        Check(find_change("remove.glb") == AssetChange::Removed,
            "missing source should be reported as removed");
        Check(catalog.Find("new.lua")->kind == AssetKind::LuaScript,
            "Lua assets should be categorized");

        std::filesystem::remove_all(directory);
    }

    void TestMalformedCatalogDoesNotReplaceCurrentState()
    {
        const auto directory = MakeTemporaryDirectory();
        const auto asset_root = directory / "assets";
        const auto catalog_path = directory / ".stratium" / "asset_catalog.v1";
        WriteFile(asset_root / "image.png", "data");

        EditorAssetCatalog catalog;
        std::string error;
        Check(catalog.Refresh(asset_root, catalog_path, error),
            "baseline scan should succeed");
        const auto entry_count = catalog.GetEntries().size();
        WriteFile(catalog_path, "invalid catalog\n");
        Check(!catalog.Refresh(asset_root, catalog_path, error),
            "malformed catalog should fail explicitly");
        Check(!error.empty(), "catalog failure should provide a diagnostic");
        Check(catalog.GetEntries().size() == entry_count,
            "failed refresh should preserve the in-memory catalog");

        std::filesystem::remove_all(directory);
    }

} // namespace

int main()
{
    TestStablePathIdsAndMetadata();
    TestAddedModifiedAndRemovedFiles();
    TestMalformedCatalogDoesNotReplaceCurrentState();
    std::cout << "Editor asset catalog tests passed.\n";
    return EXIT_SUCCESS;
}
