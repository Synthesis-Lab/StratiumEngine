#pragma once

#include "ScriptEngineAssetsBindings.hpp"

#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SpriteSheet.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

namespace Stratium::Scripting::Detail {

    struct GraphicsBindingContext {
        World* world = nullptr;
        Assets::AssetManager* assets = nullptr;
        Graphics::Renderer* renderer = nullptr;
        ModelResourceMap* model_resources = nullptr;
        ModelInstanceMap* model_instances = nullptr;
        std::unordered_map<std::string, Graphics::TextureHandle>* script_textures = nullptr;
        ProjectAssetResolver resolve_project_asset;
        std::function<bool(Graphics::MeshHandle&, std::string&)> ensure_script_quad;
        std::function<bool(ECS::Entity, std::uint64_t, std::string&)> create_model_instance;
    };

    sol::table CreateGraphicsModule(
        sol::state& lua, GraphicsBindingContext& context);

} // namespace Stratium::Scripting::Detail