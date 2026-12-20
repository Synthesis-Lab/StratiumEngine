#pragma once

#include "ScriptEngineModelState.hpp"

#include "StratiumEngine/Assets/AssetManager.hpp"

#include <sol/sol.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>

namespace Stratium::Scripting::Detail {

    using ProjectAssetResolver = std::function<bool(
        const std::string&, std::initializer_list<std::string_view>,
        std::uintmax_t, std::filesystem::path&, std::string&, std::string&)>;

    sol::table CreateAssetsModule(
        sol::state& lua, Assets::AssetManager* assets,
        ProjectAssetResolver resolve_project_asset,
        ModelResourceMap& model_resources,
        std::uint64_t& next_model_resource_id);

} // namespace Stratium::Scripting::Detail