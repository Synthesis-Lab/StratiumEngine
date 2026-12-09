#pragma once

#include "StratiumEngine/Graphics/Renderer.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Stratium::Editor::Detail {

    struct ImportedGltfTexture {
        std::string asset_id;
        std::vector<std::byte> png_bytes;
    };

    struct ImportedGltfMesh {
        std::string asset_id;
        std::vector<Graphics::Vertex3D> vertices;
        std::shared_ptr<const ImportedGltfTexture> base_color_texture;
        bool alpha_blended = false;
    };

    using GltfMeshConsumer =
        std::function<bool(ImportedGltfMesh&&, std::string&)>;

    bool ParseGltfMeshes(
        std::string_view asset_path, std::span<const std::byte> bytes,
        const GltfMeshConsumer& consume_mesh, std::string& error);

} // namespace Stratium::Editor::Detail
