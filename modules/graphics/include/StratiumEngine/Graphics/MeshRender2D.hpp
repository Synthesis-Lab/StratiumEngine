#pragma once

#include "StratiumEngine/Graphics/Renderer.hpp"

#include <cstdint>
#include <string>

namespace Stratium::Graphics {

    struct MeshRender2D {
        MeshHandle mesh;
        std::int32_t layer = 0;
        bool visible = true;
        std::string asset_id;
        TextureHandle texture;
        std::string texture_asset_id;
        glm::vec4 tint{1.0f};
    };

} // namespace Stratium::Graphics
