#pragma once

#include "StratiumEngine/Graphics/Renderer.hpp"

#include <string>

namespace Stratium::Graphics {

    struct MeshRender {
        MeshHandle mesh;
        bool visible = true;
        std::string asset_id;
        TextureHandle texture;
        bool alpha_blended = false;
    };

} // namespace Stratium::Graphics
