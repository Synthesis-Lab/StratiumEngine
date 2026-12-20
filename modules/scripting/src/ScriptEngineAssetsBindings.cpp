#include "ScriptEngineAssetsBindings.hpp"

#include "StratiumEngine/Assets/GltfImporter.hpp"

#include <filesystem>
#include <string>
#include <tuple>
#include <utility>

namespace Stratium::Scripting::Detail {
    namespace {

        constexpr std::uintmax_t MaximumScriptReadableAssetBytes =
            1024u * 1024u;
        constexpr std::uintmax_t MaximumScriptModelAssetBytes =
            256u * 1024u * 1024u;

    } // namespace

    sol::table CreateAssetsModule(
        sol::state& lua, Assets::AssetManager* assets,
        ProjectAssetResolver resolve_project_asset,
        ModelResourceMap& model_resources,
        std::uint64_t& next_model_resource_id)
    {
        auto* resources = &model_resources;
        auto* next_resource_id = &next_model_resource_id;
        const auto asset_resolver = std::move(resolve_project_asset);
        auto module = lua.create_table();
        module.set_function(
            "read_text",
            [&lua, assets, resolve_project_asset = asset_resolver](
                const std::string& asset_id)
                -> std::tuple<sol::object, std::string> {
                std::filesystem::path path;
                std::string relative_path;
                std::string error;
                if (!resolve_project_asset(
                        asset_id, {".json", ".toml", ".txt", ".csv"},
                        MaximumScriptReadableAssetBytes, path, relative_path,
                        error)) {
                    return {sol::make_object(lua, sol::nil), error};
                }
                if (!assets || !assets->IsInitialized()) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "AssetManager is unavailable."};
                }
                const auto handle = assets->Load(relative_path);
                if (!handle) {
                    return {
                        sol::make_object(lua, sol::nil), assets->GetLastError()};
                }
                const auto* asset = assets->Get(handle);
                if (!asset) {
                    assets->Unload(handle);
                    return {
                        sol::make_object(lua, sol::nil),
                        "AssetManager returned an invalid asset handle."};
                }
                std::string contents = asset->content;
                if (!assets->Unload(handle)) {
                    return {
                        sol::make_object(lua, sol::nil), assets->GetLastError()};
                }
                return {
                    sol::make_object(lua, std::move(contents)), {}};
            });
        module.set_function(
            "load_model",
            [&lua, assets, resolve_project_asset = asset_resolver,
             resources, next_resource_id](const std::string& asset_id)
                -> std::tuple<sol::object, std::string> {
                if (!assets || !assets->IsInitialized()) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "AssetManager is unavailable."};
                }
                std::filesystem::path absolute_path;
                std::string relative_path;
                std::string error;
                if (!resolve_project_asset(
                        asset_id, {".gltf", ".glb"},
                        MaximumScriptModelAssetBytes, absolute_path,
                        relative_path, error)) {
                    return {
                        sol::make_object(lua, sol::nil), std::move(error)};
                }
                Assets::ModelAsset asset;
                if (!Assets::ImportGltfModel(
                        *assets, relative_path, asset, error)) {
                    return {
                        sol::make_object(lua, sol::nil), std::move(error)};
                }
                if (*next_resource_id == 0) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "Model resource handle capacity is exhausted."};
                }

                const auto resource_id = (*next_resource_id)++;
                ModelResource resource;
                resource.source_asset_id = asset_id;
                resource.asset = std::move(asset);
                resource.textures.resize(resource.asset.textures.size());
                const auto [resource_iterator, inserted] =
                    resources->emplace(resource_id, std::move(resource));
                if (!inserted) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "Could not allocate a unique model resource handle."};
                }

                auto result = lua.create_table();
                result["handle"] = resource_id;
                result["source"] = asset_id;
                result["primitive_count"] =
                    resource_iterator->second.asset.primitives.size();
                result["texture_count"] =
                    resource_iterator->second.asset.textures.size();
                auto animations = lua.create_table();
                for (std::size_t index = 0;
                     index < resource_iterator->second.asset.animations.size();
                     ++index) {
                    const auto& animation =
                        resource_iterator->second.asset.animations[index];
                    auto animation_info = lua.create_table();
                    animation_info["index"] = index + 1;
                    animation_info["name"] = animation.name;
                    animation_info["channel_count"] = animation.channels.size();
                    animations[index + 1] = animation_info;
                }
                result["animations"] = animations;
                return {sol::make_object(lua, result), {}};
            });
        return module;
    }

} // namespace Stratium::Scripting::Detail