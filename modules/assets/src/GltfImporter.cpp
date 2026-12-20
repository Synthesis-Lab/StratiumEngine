#include "StratiumEngine/Assets/GltfImporter.hpp"

#include "GltfModelParser.hpp"

#include <vector>

namespace Stratium::Assets {

    bool ImportGltfModel(
        AssetManager& asset_manager, std::string_view relative_path,
        ModelAsset& model, std::string& error)
    {
        model = {};
        error.clear();
        const auto handle = asset_manager.Load(relative_path);
        if (!handle) {
            error = "Could not load glTF asset: " +
                asset_manager.GetLastError();
            return false;
        }
        const auto* asset = asset_manager.Get(handle);
        if (asset == nullptr) {
            error = "Loaded glTF asset could not be accessed.";
            if (!asset_manager.Unload(handle)) {
                error += " Asset cleanup failed: " +
                    asset_manager.GetLastError();
            }
            return false;
        }
        const std::string normalized_path = asset->path;
        const auto source_bytes = asset->GetBytes();
        const std::vector<std::byte> bytes{
            source_bytes.begin(), source_bytes.end()};

        const bool imported = Detail::ParseGltfModel(
            asset_manager, normalized_path, bytes, model, error);
        if (!asset_manager.Unload(handle)) {
            error = (error.empty() ? std::string{} : error + " ") +
                "Could not release glTF asset: " +
                asset_manager.GetLastError();
            model = {};
            return false;
        }
        if (!imported) {
            model = {};
            return false;
        }
        return true;
    }

    bool ImportGltfAsset(
        AssetManager& asset_manager, std::string_view relative_path,
        ModelAsset& model, std::string& error)
    {
        if (!ImportGltfModel(asset_manager, relative_path, model, error)) {
            return false;
        }
        for (const auto& primitive : model.primitives) {
            if ((primitive.texcoord_set_mask & ~std::uint8_t{1}) != 0) {
                model = {};
                error =
                    "The frozen Editor glTF import path only TEXCOORD_0 is supported.";
                return false;
            }
        }
        for (const auto& material : model.materials) {
            if (material.base_color_texture != InvalidModelIndex &&
                material.base_color_texcoord != 0) {
                model = {};
                error =
                    "The frozen Editor glTF import path only TEXCOORD_0 is supported.";
                return false;
            }
        }
        for (auto& primitive : model.primitives) {
            if (primitive.material_index == InvalidModelIndex) {
                continue;
            }
            if (primitive.material_index >= model.materials.size()) {
                model = {};
                error = "The frozen Editor glTF importer references a missing material.";
                return false;
            }
            const auto& material = model.materials[primitive.material_index];
            primitive.alpha_blended =
                material.alpha_mode == ModelAlphaMode::Blend;
            for (auto& vertex : primitive.vertices) {
                vertex.color *= glm::vec3{material.base_color_factor};
                vertex.alpha *= material.base_color_factor.a;
                vertex.alpha_cutoff = material.alpha_mode == ModelAlphaMode::Mask
                    ? material.alpha_cutoff
                    : 0.0f;
                vertex.metallic = material.metallic_factor;
                vertex.roughness = material.roughness_factor;
                vertex.lighting_enabled = 1.0f;
            }
        }
        error.clear();
        return true;
    }

} // namespace Stratium::Assets
