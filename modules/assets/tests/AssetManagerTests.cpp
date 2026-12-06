#include "StratiumEngine/Assets/AssetManager.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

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
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            m_path = std::filesystem::temp_directory_path() /
                     ("StratiumAssetsTests-" + std::to_string(stamp));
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

    void WriteFile(const std::filesystem::path& path, const std::string& content)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary);
        file.write(content.data(), static_cast<std::streamsize>(content.size()));
        Check(static_cast<bool>(file), "test asset should be written");
    }

    void TestLoadCacheAndUnload()
    {
        TemporaryDirectory directory;
        WriteFile(directory.Path() / "scripts" / "startup.lua", "return 42\n");

        Stratium::Assets::AssetManager manager;
        Check(manager.Initialize({directory.Path()}), "asset manager should initialize");
        Check(manager.IsInitialized(), "asset manager should report initialized state");

        const auto first = manager.Load("scripts/startup.lua");
        Check(static_cast<bool>(first), "existing asset should load");
        const auto* asset = manager.Get(first);
        Check(asset != nullptr, "loaded asset should be retrievable");
        Check(asset->path == "scripts/startup.lua", "asset should retain its relative path");
        Check(asset->GetText() == "return 42\n", "text content should be available");
        Check(asset->GetBytes().size() == 10, "binary view should expose exact file bytes");

        const auto cached = manager.Load("scripts/./startup.lua");
        Check(cached == first, "normalized duplicate paths should use the cached asset");
        Check(manager.Unload(first), "loaded asset should unload");
        Check(manager.Get(first) != nullptr,
            "duplicate loads should retain the asset until each reference is unloaded");
        Check(manager.Unload(cached), "the cached reference should release");
        Check(manager.Get(first) == nullptr, "unloaded handle should become invalid");
        Check(!manager.Unload(first), "stale handle should not unload a later asset");

        const auto reloaded = manager.Load("scripts/startup.lua");
        Check(static_cast<bool>(reloaded), "asset should reload after unload");
        Check(reloaded.index == first.index, "released slot should be reusable");
        Check(reloaded.generation != first.generation, "reused slot should advance generation");
        Check(manager.Get(first) == nullptr, "stale handle must remain invalid after slot reuse");
    }

    void TestInvalidPathsAndMissingAssets()
    {
        TemporaryDirectory directory;
        Stratium::Assets::AssetManager manager;
        Check(manager.Initialize({directory.Path()}), "asset manager should initialize");

        Check(!manager.Load("../outside.txt"), "path traversal should be rejected");
        Check(!manager.GetLastError().empty(), "path traversal should report an error");
        Check(!manager.Load(std::string_view{"bad\0path", 8}),
            "paths containing null characters should be rejected");
        Check(!manager.Load("missing.txt"), "missing files should fail to load");
        Check(manager.GetLastError().find("open") != std::string::npos,
            "missing files should report an open error");
        Check(!manager.Load(""), "empty paths should be rejected");
    }

    void TestWritePersistsAndRefreshesCachedAssets()
    {
        TemporaryDirectory directory;
        Stratium::Assets::AssetManager manager;
        Check(manager.Initialize({directory.Path()}),
            "asset manager should initialize for writes");

        Check(manager.Write("scripts/startup.lua", "return 1\n"),
            "writing a new asset should create nested asset directories");
        const auto handle = manager.Load("scripts/startup.lua");
        Check(static_cast<bool>(handle),
            "a newly written asset should be loadable");
        Check(manager.Get(handle)->GetText() == "return 1\n",
            "loaded contents should match the written data");

        Check(manager.Write("scripts/startup.lua", "return 2\n"),
            "writing an existing asset should replace it");
        Check(manager.Get(handle)->GetText() == "return 2\n",
            "writing should refresh an already cached asset without invalidating its handle");
        Check(manager.Unload(handle),
            "the refreshed asset handle should remain unloadable");
        manager.Shutdown();
        Check(manager.Initialize({directory.Path()}),
            "asset manager should reinitialize for disk persistence checks");
        const auto persisted = manager.Load("scripts/startup.lua");
        Check(static_cast<bool>(persisted) &&
              manager.Get(persisted)->GetText() == "return 2\n",
            "written asset bytes should persist across manager reinitialization");

        Check(!manager.Write("../outside.lua", "return false"),
            "writes escaping the asset root should be rejected");
        Check(!std::filesystem::exists(directory.Path().parent_path() / "outside.lua"),
            "rejected writes should not create files outside the asset root");
        Check(manager.Write("scripts/startup.lua", std::string_view{"x\0y", 3}),
            "asset writes should support embedded null bytes");
        const auto binary = manager.Load("scripts/startup.lua");
        Check(static_cast<bool>(binary) &&
              manager.Get(binary)->GetBytes().size() == 3,
            "asset writes should support binary content");
    }

    void TestSymlinkCannotEscapeRoot()
    {
        TemporaryDirectory directory;
        const auto root = directory.Path() / "root";
        const auto outside = directory.Path() / "outside";
        std::filesystem::create_directories(root);
        WriteFile(outside / "secret.txt", "outside");

        std::error_code error;
        std::filesystem::create_directory_symlink(outside, root / "link", error);
        if (error) {
            return;
        }

        Stratium::Assets::AssetManager manager;
        Check(manager.Initialize({root}), "asset manager should initialize");
        Check(!manager.Load("link/secret.txt"),
            "a symlink targeting outside the root should not load");
    }

    void TestShutdownInvalidatesHandles()
    {
        TemporaryDirectory directory;
        WriteFile(directory.Path() / "asset.bin", std::string("A\0B", 3));

        Stratium::Assets::AssetManager manager;
        Check(manager.Initialize({directory.Path()}), "asset manager should initialize");
        const auto old_handle = manager.Load("asset.bin");
        Check(manager.Get(old_handle)->GetBytes().size() == 3,
            "binary assets should preserve embedded null bytes");

        manager.Shutdown();
        Check(!manager.IsInitialized(), "shutdown should clear initialized state");
        Check(manager.Get(old_handle) == nullptr, "shutdown should invalidate loaded handles");
        Check(!manager.Load("asset.bin"), "loads before initialization should fail");

        Check(manager.Initialize({directory.Path()}), "manager should reinitialize");
        const auto new_handle = manager.Load("asset.bin");
        Check(static_cast<bool>(new_handle), "asset should load after reinitialization");
        Check(manager.Get(old_handle) == nullptr,
            "handles from before shutdown must not become valid again");
    }

} // namespace

int main()
{
    TestLoadCacheAndUnload();
    TestInvalidPathsAndMissingAssets();
    TestWritePersistsAndRefreshesCachedAssets();
    TestSymlinkCannotEscapeRoot();
    TestShutdownInvalidatesHandles();
    std::cout << "Asset manager tests passed.\n";
    return EXIT_SUCCESS;
}
