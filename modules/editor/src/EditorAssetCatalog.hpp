#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Stratium::Editor::Detail {

    enum class AssetKind {
        Image,
        GltfBinary,
        ObjModel,
        ObjMaterialLibrary,
        TrueTypeFont,
        LuaScript,
        Audio,
        JsonData,
        Scene,
        Unsupported
    };

    enum class AssetChange {
        Added,
        Modified,
        Unchanged,
        Removed
    };

    struct AssetCatalogEntry {
        std::string relative_path;
        std::string asset_id;
        AssetKind kind = AssetKind::Unsupported;
        std::uintmax_t size_bytes = 0;
        std::int64_t last_write_time_ticks = 0;
        AssetChange change = AssetChange::Unchanged;
    };

    class EditorAssetCatalog {
    public:
        bool Refresh(
            const std::filesystem::path& asset_root,
            const std::filesystem::path& catalog_path, std::string& error);

        const std::vector<AssetCatalogEntry>& GetEntries() const noexcept;
        const std::vector<AssetCatalogEntry>& GetChanges() const noexcept;
        const AssetCatalogEntry* Find(std::string_view relative_path) const noexcept;

    private:
        std::vector<AssetCatalogEntry> m_entries;
        std::vector<AssetCatalogEntry> m_changes;
    };

    const char* GetAssetKindName(AssetKind kind) noexcept;
    const char* GetAssetChangeName(AssetChange change) noexcept;

} // namespace Stratium::Editor::Detail
