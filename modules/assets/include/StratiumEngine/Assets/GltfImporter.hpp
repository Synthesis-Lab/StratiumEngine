#pragma once

#include "StratiumEngine/Assets/AssetManager.hpp"
#include "StratiumEngine/Assets/ModelAsset.hpp"

#include <string>
#include <string_view>

namespace Stratium::Assets {

    bool ImportGltfModel(
        AssetManager& asset_manager, std::string_view relative_path,
        ModelAsset& model, std::string& error);

    bool ImportGltfAsset(
        AssetManager& asset_manager, std::string_view relative_path,
        ModelAsset& model, std::string& error);

} // namespace Stratium::Assets