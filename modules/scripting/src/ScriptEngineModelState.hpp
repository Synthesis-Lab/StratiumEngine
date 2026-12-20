#pragma once

#include "StratiumEngine/Assets/ModelAsset.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Graphics/Renderer.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Stratium::Scripting::Detail {

    struct ModelResource {
        std::string source_asset_id;
        Assets::ModelAsset asset;
        std::vector<Graphics::TextureHandle> textures;
    };

    struct ModelPrimitiveInstance {
        std::uint32_t node_index = Assets::InvalidModelIndex;
        std::uint32_t primitive_index = Assets::InvalidModelIndex;
        ECS::Entity entity;
        Graphics::MeshHandle mesh;
        bool needs_deformation = false;
    };

    struct ModelInstance {
        std::uint64_t resource_id = 0;
        ECS::Entity root;
        std::vector<ECS::Entity> node_entities;
        std::vector<ECS::Entity> owned_entities;
        std::vector<ModelPrimitiveInstance> primitives;
        std::optional<std::uint32_t> animation_index;
        float animation_time = 0.0f;
        bool looping = true;
        bool playing = false;
        bool reset_pose = false;
    };

    using ModelResourceMap = std::unordered_map<std::uint64_t, ModelResource>;
    using ModelInstanceMap = std::unordered_map<std::uint64_t, ModelInstance>;

} // namespace Stratium::Scripting::Detail