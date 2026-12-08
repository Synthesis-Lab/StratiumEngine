#pragma once

#include "StratiumEngine/Graphics/Renderer.hpp"

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Stratium::Editor::Detail {

    struct ImportedGltfMesh {
        std::string asset_id;
        std::vector<Graphics::Vertex3D> vertices;
    };

    using GltfMeshConsumer =
        std::function<bool(ImportedGltfMesh&&, std::string&)>;

    bool ParseGltfMeshes(
        std::string_view asset_path, std::span<const std::byte> bytes,
        const GltfMeshConsumer& consume_mesh, std::string& error);

} // namespace Stratium::Editor::Detail
