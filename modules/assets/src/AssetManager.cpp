#include "StratiumEngine/Assets/AssetManager.hpp"

#include <algorithm>
#include <atomic>
#include <cwctype>
#include <fstream>
#include <limits>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Stratium::Assets {
    namespace {

        bool PathComponentEqual(
            const std::filesystem::path& left,
            const std::filesystem::path& right)
        {
#ifdef _WIN32
            const auto left_text = left.native();
            const auto right_text = right.native();
            if (left_text.size() != right_text.size()) {
                return false;
            }
            return std::equal(
                left_text.begin(),
                left_text.end(),
                right_text.begin(),
                [](wchar_t lhs, wchar_t rhs) {
                    return std::towlower(lhs) == std::towlower(rhs);
                });
#else
            return left == right;
#endif
        }

        bool IsWithinRoot(
            const std::filesystem::path& root,
            const std::filesystem::path& candidate)
        {
            auto root_part = root.begin();
            auto candidate_part = candidate.begin();
            for (; root_part != root.end(); ++root_part, ++candidate_part) {
                if (candidate_part == candidate.end() ||
                    !PathComponentEqual(*root_part, *candidate_part)) {
                    return false;
                }
            }
            return candidate_part != candidate.end();
        }

        bool IsWithinOrEqualRoot(
            const std::filesystem::path& root,
            const std::filesystem::path& candidate)
        {
            auto root_part = root.begin();
            auto candidate_part = candidate.begin();
            for (; root_part != root.end(); ++root_part, ++candidate_part) {
                if (candidate_part == candidate.end() ||
                    !PathComponentEqual(*root_part, *candidate_part)) {
                    return false;
                }
            }
            return true;
        }

        std::filesystem::path Utf8Path(std::string_view path)
        {
            std::u8string utf8;
            utf8.reserve(path.size());
            for (const unsigned char byte : path) {
                utf8.push_back(static_cast<char8_t>(byte));
            }
            return std::filesystem::path(utf8);
        }

    } // namespace

    class AssetManager::Impl {
    public:
        struct Slot {
            AssetData data;
            std::uint32_t generation = 1;
            std::uint32_t references = 0;
            bool occupied = false;
        };

        bool Initialize(const AssetManagerConfig& config)
        {
            if (m_initialized) {
                m_last_error = "Asset manager is already initialized.";
                return false;
            }
            if (config.root_directory.empty()) {
                m_last_error = "Asset root directory cannot be empty.";
                return false;
            }

            std::error_code error;
            const auto root = std::filesystem::weakly_canonical(
                config.root_directory, error);
            if (error || !std::filesystem::is_directory(root, error) || error) {
                m_last_error = "Asset root directory does not exist or is inaccessible: " +
                               config.root_directory.string();
                return false;
            }

            m_root_directory = root;
            m_initialized = true;
            m_last_error.clear();
            return true;
        }

        void Shutdown()
        {
            m_path_to_index.clear();
            m_free_indices.clear();
            for (std::size_t i = 0; i < m_slots.size(); ++i) {
                auto& slot = m_slots[i];
                if (slot.occupied) {
                    AdvanceGeneration(slot);
                }
                slot.data = {};
                slot.references = 0;
                slot.occupied = false;
                m_free_indices.push_back(static_cast<std::uint32_t>(i));
            }
            m_root_directory.clear();
            m_initialized = false;
            m_last_error.clear();
        }

        AssetHandle Load(std::string_view relative_path)
        {
            if (!m_initialized) {
                m_last_error = "Asset manager is not initialized.";
                return {};
            }
            if (relative_path.empty()) {
                m_last_error = "Asset path cannot be empty.";
                return {};
            }
            if (relative_path.find('\0') != std::string_view::npos) {
                m_last_error = "Asset path cannot contain null characters.";
                return {};
            }

            std::filesystem::path relative;
            try {
                relative = Utf8Path(relative_path);
            } catch (const std::exception&) {
                m_last_error = "Asset path is not valid UTF-8.";
                return {};
            }
            if (relative.is_absolute() || relative.has_root_name()) {
                m_last_error = "Asset path must be relative to the asset root.";
                return {};
            }
            for (const auto& component : relative) {
                if (component == "..") {
                    m_last_error = "Asset path cannot escape the asset root.";
                    return {};
                }
            }

            relative = relative.lexically_normal();
            const std::string cache_key = relative.generic_string();
            const auto cached = m_path_to_index.find(cache_key);
            if (cached != m_path_to_index.end()) {
                auto& slot = m_slots[cached->second];
                if (slot.references == std::numeric_limits<std::uint32_t>::max()) {
                    m_last_error = "Asset reference count has been exhausted.";
                    return {};
                }
                ++slot.references;
                m_last_error.clear();
                return {cached->second, slot.generation};
            }

            std::error_code error;
            const auto absolute_path = std::filesystem::weakly_canonical(
                m_root_directory / relative, error);
            if (error || !IsWithinRoot(m_root_directory, absolute_path)) {
                m_last_error = "Asset path resolves outside the asset root.";
                return {};
            }

            std::ifstream file(absolute_path, std::ios::binary);
            if (!file) {
                m_last_error = "Failed to open asset: " + std::string(relative_path);
                return {};
            }

            file.seekg(0, std::ios::end);
            const auto file_size = file.tellg();
            if (file_size < 0 ||
                static_cast<std::uintmax_t>(file_size) >
                    static_cast<std::uintmax_t>(std::numeric_limits<std::size_t>::max()) ||
                static_cast<std::uintmax_t>(file_size) >
                    static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) {
                m_last_error = "Asset has an unsupported size: " + std::string(relative_path);
                return {};
            }
            file.seekg(0, std::ios::beg);

            std::string content(static_cast<std::size_t>(file_size), '\0');
            if (!content.empty()) {
                file.read(content.data(), static_cast<std::streamsize>(content.size()));
                if (!file) {
                    m_last_error = "Failed to read asset: " + std::string(relative_path);
                    return {};
                }
            }

            const std::uint32_t index = AcquireSlot();
            if (index == AssetHandle::InvalidIndex) {
                return {};
            }
            auto& slot = m_slots[index];
            slot.data.path = cache_key;
            slot.data.content = std::move(content);
            slot.references = 1;
            slot.occupied = true;
            m_path_to_index.emplace(cache_key, index);
            m_last_error.clear();
            return {index, slot.generation};
        }

        bool Write(std::string_view relative_path, std::string_view content)
        {
            if (content.size() >
                static_cast<std::size_t>(
                    std::numeric_limits<std::streamsize>::max())) {
                m_last_error = "Asset content exceeds the supported write size.";
                return false;
            }
            std::string cache_key;
            std::filesystem::path target_path;
            if (!ResolveWritePath(relative_path, cache_key, target_path)) {
                return false;
            }

            static std::atomic_uint64_t temporary_sequence{0};
            auto temporary_path = target_path;
            temporary_path += ".tmp-" + std::to_string(
                temporary_sequence.fetch_add(1, std::memory_order_relaxed));
            std::ofstream file(temporary_path, std::ios::binary | std::ios::trunc);
            if (!file) {
                m_last_error = "Could not open temporary asset file for writing: " +
                               temporary_path.string();
                return false;
            }
            file.write(content.data(), static_cast<std::streamsize>(content.size()));
            file.flush();
            if (!file) {
                m_last_error = "Could not write complete asset file: " +
                               temporary_path.string();
                file.close();
                std::error_code cleanup_error;
                std::filesystem::remove(temporary_path, cleanup_error);
                return false;
            }
            file.close();
            if (!file) {
                m_last_error = "Could not close asset file: " +
                               temporary_path.string();
                std::error_code cleanup_error;
                std::filesystem::remove(temporary_path, cleanup_error);
                return false;
            }

#ifdef _WIN32
            if (!MoveFileExW(
                    temporary_path.c_str(), target_path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                m_last_error = "Could not replace asset file (Windows error " +
                        std::to_string(::GetLastError()) + "): " + target_path.string();
                std::error_code cleanup_error;
                std::filesystem::remove(temporary_path, cleanup_error);
                return false;
            }
#else
            std::error_code replace_error;
            std::filesystem::rename(temporary_path, target_path, replace_error);
            if (replace_error) {
                m_last_error = "Could not replace asset file: " +
                               replace_error.message();
                std::error_code cleanup_error;
                std::filesystem::remove(temporary_path, cleanup_error);
                return false;
            }
#endif

            const auto cached = m_path_to_index.find(cache_key);
            if (cached != m_path_to_index.end()) {
                m_slots[cached->second].data.content.assign(content);
            }
            m_last_error.clear();
            return true;
        }

        bool Unload(AssetHandle asset)
        {
            auto* slot = FindSlot(asset);
            if (!slot) {
                m_last_error = "Cannot unload an invalid or stale asset handle.";
                return false;
            }
            if (slot->references > 1) {
                --slot->references;
                m_last_error.clear();
                return true;
            }

            m_path_to_index.erase(slot->data.path);
            slot->data = {};
            slot->references = 0;
            slot->occupied = false;
            AdvanceGeneration(*slot);
            m_free_indices.push_back(asset.index);
            m_last_error.clear();
            return true;
        }

        const AssetData* Get(AssetHandle asset) const noexcept
        {
            const auto* slot = FindSlot(asset);
            return slot ? &slot->data : nullptr;
        }

        bool IsInitialized() const noexcept
        {
            return m_initialized;
        }

        const std::filesystem::path& GetRootDirectory() const noexcept
        {
            return m_root_directory;
        }

        const std::string& GetLastError() const noexcept
        {
            return m_last_error;
        }

    private:
        bool ResolveWritePath(
            std::string_view relative_path, std::string& cache_key,
            std::filesystem::path& target_path)
        {
            if (!m_initialized) {
                m_last_error = "Asset manager is not initialized.";
                return false;
            }
            if (relative_path.empty() ||
                relative_path.find('\0') != std::string_view::npos) {
                m_last_error = "Asset path is empty or contains null characters.";
                return false;
            }

            std::filesystem::path relative;
            try {
                relative = Utf8Path(relative_path);
            } catch (const std::exception&) {
                m_last_error = "Asset path is not valid UTF-8.";
                return false;
            }
            if (relative.is_absolute() || relative.has_root_name()) {
                m_last_error = "Asset path must be relative to the asset root.";
                return false;
            }
            for (const auto& component : relative) {
                if (component == "..") {
                    m_last_error = "Asset path cannot escape the asset root.";
                    return false;
                }
            }

            relative = relative.lexically_normal();
            cache_key = relative.generic_string();
            if (cache_key.empty() || cache_key == ".") {
                m_last_error = "Asset path must identify a file.";
                return false;
            }
            const auto requested_path = m_root_directory / relative;
            std::error_code error;
            const auto canonical_parent = std::filesystem::weakly_canonical(
                requested_path.parent_path(), error);
            if (error ||
                !IsWithinOrEqualRoot(m_root_directory, canonical_parent)) {
                m_last_error = "Asset path resolves outside the asset root.";
                return false;
            }
            std::filesystem::create_directories(canonical_parent, error);
            if (error) {
                m_last_error = "Could not create asset directory: " +
                               error.message();
                return false;
            }
            const auto verified_parent = std::filesystem::canonical(
                canonical_parent, error);
            if (error ||
                !IsWithinOrEqualRoot(m_root_directory, verified_parent)) {
                m_last_error = "Asset directory resolves outside the asset root.";
                return false;
            }

            target_path = verified_parent / requested_path.filename();
            if (std::filesystem::exists(target_path, error)) {
                if (error) {
                    m_last_error = "Could not inspect existing asset: " +
                                   error.message();
                    return false;
                }
                const auto canonical_target =
                    std::filesystem::weakly_canonical(target_path, error);
                if (error || !IsWithinRoot(m_root_directory, canonical_target)) {
                    m_last_error = "Existing asset resolves outside the asset root.";
                    return false;
                }
                if (std::filesystem::is_directory(canonical_target, error) || error) {
                    m_last_error = "Asset write target must be a file.";
                    return false;
                }
                target_path = canonical_target;
            }
            return true;
        }

        static void AdvanceGeneration(Slot& slot)
        {
            ++slot.generation;
            if (slot.generation == 0) {
                ++slot.generation;
            }
        }

        std::uint32_t AcquireSlot()
        {
            if (m_free_indices.empty()) {
                if (m_slots.size() >= AssetHandle::InvalidIndex) {
                    m_last_error = "Asset handle capacity has been exhausted.";
                    return AssetHandle::InvalidIndex;
                }
                m_slots.emplace_back();
                return static_cast<std::uint32_t>(m_slots.size() - 1);
            }

            const std::uint32_t index = m_free_indices.back();
            m_free_indices.pop_back();
            return index;
        }

        Slot* FindSlot(AssetHandle asset) noexcept
        {
            if (!asset || asset.index >= m_slots.size()) {
                return nullptr;
            }
            auto& slot = m_slots[asset.index];
            return slot.occupied && slot.generation == asset.generation ? &slot : nullptr;
        }

        const Slot* FindSlot(AssetHandle asset) const noexcept
        {
            if (!asset || asset.index >= m_slots.size()) {
                return nullptr;
            }
            const auto& slot = m_slots[asset.index];
            return slot.occupied && slot.generation == asset.generation ? &slot : nullptr;
        }

        std::filesystem::path m_root_directory;
        std::vector<Slot> m_slots;
        std::vector<std::uint32_t> m_free_indices;
        std::unordered_map<std::string, std::uint32_t> m_path_to_index;
        bool m_initialized = false;
        std::string m_last_error;
    };

    AssetManager::AssetManager() : m_impl(std::make_unique<Impl>()) {}
    AssetManager::~AssetManager() = default;
    AssetManager::AssetManager(AssetManager&&) noexcept = default;
    AssetManager& AssetManager::operator=(AssetManager&&) noexcept = default;

    bool AssetManager::Initialize(const AssetManagerConfig& config)
    {
        return m_impl && m_impl->Initialize(config);
    }

    void AssetManager::Shutdown()
    {
        if (m_impl) {
            m_impl->Shutdown();
        }
    }

    AssetHandle AssetManager::Load(std::string_view relative_path)
    {
        return m_impl ? m_impl->Load(relative_path) : AssetHandle{};
    }

    bool AssetManager::Write(
        std::string_view relative_path, std::string_view content)
    {
        return m_impl && m_impl->Write(relative_path, content);
    }

    bool AssetManager::Unload(AssetHandle asset)
    {
        return m_impl && m_impl->Unload(asset);
    }

    const AssetData* AssetManager::Get(AssetHandle asset) const noexcept
    {
        return m_impl ? m_impl->Get(asset) : nullptr;
    }

    bool AssetManager::IsInitialized() const noexcept
    {
        return m_impl && m_impl->IsInitialized();
    }

    const std::filesystem::path& AssetManager::GetRootDirectory() const noexcept
    {
        static const std::filesystem::path empty_path;
        return m_impl ? m_impl->GetRootDirectory() : empty_path;
    }

    const std::string& AssetManager::GetLastError() const noexcept
    {
        static const std::string no_impl_error = "Asset manager has no runtime instance.";
        return m_impl ? m_impl->GetLastError() : no_impl_error;
    }

} // namespace Stratium::Assets
