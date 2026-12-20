#pragma once

#include "StratiumEngine/Assets/AssetManager.hpp"
#include "StratiumEngine/Assets/ModelAsset.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace Stratium::Assets::Detail {

    bool ParseGltfModel(
        AssetManager& asset_manager, std::string_view asset_path,
        std::span<const std::byte> bytes, ModelAsset& model,
        std::string& error);

} // namespace Stratium::Assets::Detail
