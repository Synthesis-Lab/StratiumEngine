#pragma once

#include "StratiumEngine/Graphics/Renderer.hpp"

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Stratium::Editor::Detail {

    struct ImportedObjMesh {
        std::string asset_id;
        std::string material_name;
        std::vector<Graphics::Vertex3D> vertices;
        bool alpha_blended = false;
    };

    using ObjMaterialResolver = std::function<bool(
        std::string_view, std::vector<std::byte>&, std::string&)>;
    using ObjMeshConsumer =
        std::function<bool(ImportedObjMesh&&, std::string&)>;

    bool ParseObjMeshes(
        std::string_view asset_path, std::span<const std::byte> bytes,
        const ObjMaterialResolver& resolve_material,
        const ObjMeshConsumer& consume_mesh, std::string& error);

} // namespace Stratium::Editor::Detail
