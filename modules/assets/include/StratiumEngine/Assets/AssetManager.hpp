#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace Stratium::Assets {

    struct AssetHandle {
        static constexpr std::uint32_t InvalidIndex = UINT32_MAX;

        std::uint32_t index = InvalidIndex;
        std::uint32_t generation = 0;

        explicit operator bool() const noexcept
        {
            return index != InvalidIndex;
        }

        friend bool operator==(const AssetHandle&, const AssetHandle&) = default;
    };

    struct AssetManagerConfig {
        std::filesystem::path root_directory = "assets";
    };

    struct AssetData {
        std::string path;
        std::string content;

        std::string_view GetText() const noexcept
        {
            return content;
        }

        std::span<const std::byte> GetBytes() const noexcept
        {
            return {
                reinterpret_cast<const std::byte*>(content.data()),
                content.size()
            };
        }
    };

    class AssetManager {
    public:
        AssetManager();
        ~AssetManager();

        AssetManager(const AssetManager&) = delete;
        AssetManager& operator=(const AssetManager&) = delete;
        AssetManager(AssetManager&&) noexcept;
        AssetManager& operator=(AssetManager&&) noexcept;

        bool Initialize(const AssetManagerConfig& config = {});
        void Shutdown();

        AssetHandle Load(std::string_view relative_path);
        bool Write(std::string_view relative_path, std::string_view content);
        bool Unload(AssetHandle asset);
        const AssetData* Get(AssetHandle asset) const noexcept;

        bool IsInitialized() const noexcept;
        const std::filesystem::path& GetRootDirectory() const noexcept;
        const std::string& GetLastError() const noexcept;

    private:
        class Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Assets
