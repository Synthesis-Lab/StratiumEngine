#include "ScriptEngineAssetsBindings.hpp"

#include "StratiumEngine/Assets/GltfImporter.hpp"

#include <filesystem>
#include <string>
#include <utility>

namespace Stratium::Scripting::Detail {
    namespace {

        constexpr std::uintmax_t MaximumScriptReadableAssetBytes =
            1024u * 1024u;
        constexpr std::uintmax_t MaximumScriptModelAssetBytes =
            256u * 1024u * 1024u;

    } // namespace

    void PushAssetsModule(
        lua_State* lua, Assets::AssetManager* assets,
        ProjectAssetResolver resolve_project_asset,
        ModelResourceMap& model_resources,
        std::uint64_t& next_model_resource_id)
    {
        auto* resources = &model_resources;
        auto* next_resource_id = &next_model_resource_id;
        const auto asset_resolver = std::move(resolve_project_asset);
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);

        SetTableFunction(
            lua, module_index, "read_text",
            [assets, resolve_project_asset = asset_resolver](lua_State* state) {
                const std::string asset_id = CheckString(state, 1);
                std::filesystem::path path;
                std::string relative_path;
                std::string error;
                if (!resolve_project_asset(
                        asset_id, {".json", ".toml", ".txt", ".csv"},
                        MaximumScriptReadableAssetBytes, path, relative_path,
                        error)) {
                    return PushNilErrorTuple(state, error);
                }
                if (!assets || !assets->IsInitialized()) {
                    return PushNilErrorTuple(
                        state, "AssetManager is unavailable.");
                }
                const auto handle = assets->Load(relative_path);
                if (!handle) {
                    return PushNilErrorTuple(state, assets->GetLastError());
                }
                const auto* asset = assets->Get(handle);
                if (!asset) {
                    assets->Unload(handle);
                    return PushNilErrorTuple(
                        state, "AssetManager returned an invalid asset handle.");
                }
                std::string contents = asset->content;
                if (!assets->Unload(handle)) {
                    return PushNilErrorTuple(state, assets->GetLastError());
                }
                lua_pushlstring(state, contents.data(), contents.size());
                lua_pushliteral(state, "");
                return 2;
            });
        SetTableFunction(
            lua, module_index, "load_model",
            [assets, resolve_project_asset = asset_resolver,
             resources, next_resource_id](lua_State* state) {
                const std::string asset_id = CheckString(state, 1);
                if (!assets || !assets->IsInitialized()) {
                    return PushNilErrorTuple(
                        state, "AssetManager is unavailable.");
                }
                std::filesystem::path absolute_path;
                std::string relative_path;
                std::string error;
                if (!resolve_project_asset(
                        asset_id, {".gltf", ".glb"},
                        MaximumScriptModelAssetBytes, absolute_path,
                        relative_path, error)) {
                    return PushNilErrorTuple(state, error);
                }
                Assets::ModelAsset asset;
                if (!Assets::ImportGltfModel(
                        *assets, relative_path, asset, error)) {
                    return PushNilErrorTuple(state, error);
                }
                if (*next_resource_id == 0) {
                    return PushNilErrorTuple(
                        state, "Model resource handle capacity is exhausted.");
                }

                const auto resource_id = (*next_resource_id)++;
                ModelResource resource;
                resource.source_asset_id = asset_id;
                resource.asset = std::move(asset);
                resource.textures.resize(resource.asset.textures.size());
                const auto [resource_iterator, inserted] =
                    resources->emplace(resource_id, std::move(resource));
                if (!inserted) {
                    return PushNilErrorTuple(
                        state,
                        "Could not allocate a unique model resource handle.");
                }

                lua_newtable(state);
                const int result_index = lua_gettop(state);
                SetTableField(state, result_index, "handle", resource_id);
                SetTableField(state, result_index, "source", asset_id);
                SetTableField(
                    state, result_index, "primitive_count",
                    static_cast<std::uint64_t>(
                        resource_iterator->second.asset.primitives.size()));
                SetTableField(
                    state, result_index, "texture_count",
                    static_cast<std::uint64_t>(
                        resource_iterator->second.asset.textures.size()));
                lua_newtable(state);
                const int animations_index = lua_gettop(state);
                for (std::size_t index = 0;
                     index < resource_iterator->second.asset.animations.size();
                     ++index) {
                    const auto& animation =
                        resource_iterator->second.asset.animations[index];
                    lua_newtable(state);
                    const int info_index = lua_gettop(state);
                    SetTableField(
                        state, info_index, "index",
                        static_cast<std::uint64_t>(index + 1));
                    SetTableField(state, info_index, "name", animation.name);
                    SetTableField(
                        state, info_index, "channel_count",
                        static_cast<std::uint64_t>(animation.channels.size()));
                    lua_rawseti(
                        state, animations_index, static_cast<int>(index + 1));
                }
                lua_setfield(state, result_index, "animations");
                lua_pushliteral(state, "");
                return 2;
            });
    }

} // namespace Stratium::Scripting::Detail