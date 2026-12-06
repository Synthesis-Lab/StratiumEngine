#include "StratiumEngine/Editor/Editor.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"

#include <glm/gtc/type_ptr.hpp>

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Stratium::Editor {
    namespace {

        constexpr std::string_view GltfAssetPrefix = "gltf://";
        constexpr std::size_t MaximumGltfAssetBytes = 256u * 1024u * 1024u;
        constexpr std::size_t MaximumGltfPrimitiveVertices =
            5u * 1024u * 1024u;
        constexpr std::size_t MaximumGltfExpandedVertices =
            5u * 1024u * 1024u;

        std::string MakeGltfMeshAssetId(
            std::string_view asset_path, std::size_t node_index,
            std::size_t primitive_index)
        {
            return std::string{GltfAssetPrefix} + std::string{asset_path} + "#" +
                   std::to_string(node_index) + "/" +
                   std::to_string(primitive_index);
        }

        bool GetGltfAssetPath(
            std::string_view asset_id, std::string_view& asset_path)
        {
            if (!asset_id.starts_with(GltfAssetPrefix)) {
                return false;
            }
            const auto body = asset_id.substr(GltfAssetPrefix.size());
            const auto separator = body.find('#');
            if (separator == std::string_view::npos || separator == 0 ||
                separator + 1 >= body.size()) {
                return false;
            }
            asset_path = body.substr(0, separator);
            return true;
        }

        std::string NormalizeGltfAssetPath(std::string_view path)
        {
            const auto relative = std::filesystem::path{path}.lexically_normal();
            if (relative.empty() || relative.is_absolute() ||
                relative.has_root_name() || *relative.begin() == "..") {
                return {};
            }
            auto extension = relative.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            return extension == ".glb" ? relative.generic_string() : std::string{};
        }

    } // namespace

    void Editor::QueueGltfFromAsset(
        std::string asset_path, const glm::vec3& placement_position)
    {
        const auto normalized_path = NormalizeGltfAssetPath(asset_path);
        if (normalized_path.empty()) {
            SetLastError(
                "Model asset must be a binary glTF (.glb) inside the assets directory.");
            return;
        }
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before placing a 3D model.");
            return;
        }
        m_pending_gltf_asset_path = normalized_path;
        m_pending_gltf_position = placement_position;
        PushOutput("Queued glTF model import from " + m_pending_gltf_asset_path + ".");
    }

    bool Editor::LoadGltfAsset(std::string_view requested_asset_path)
    {
        const auto asset_path = NormalizeGltfAssetPath(requested_asset_path);
        if (asset_path.empty()) {
            SetLastError("glTF model path must be a project-relative .glb asset.");
            return false;
        }
        if (std::find(
                m_loaded_gltf_assets.begin(), m_loaded_gltf_assets.end(),
                asset_path) != m_loaded_gltf_assets.end()) {
            return true;
        }

        auto& assets = m_engine.GetAssets();
        const auto asset = assets.Load(asset_path);
        if (!asset) {
            SetLastError(
                "Could not load glTF asset '" + asset_path + "': " +
                assets.GetLastError());
            return false;
        }
        const auto* asset_data = assets.Get(asset);
        if (!asset_data) {
            const bool unloaded = assets.Unload(asset);
            SetLastError(
                "Loaded glTF asset could not be accessed." +
                (unloaded
                     ? std::string{}
                     : " Asset cleanup failed: " + assets.GetLastError()));
            return false;
        }
        const auto bytes = asset_data->GetBytes();
        cgltf_data* document = nullptr;
        std::vector<std::pair<std::string, Graphics::MeshHandle>> imported_meshes;
        const auto fail_import = [&](std::string message) {
            if (document) {
                cgltf_free(document);
                document = nullptr;
            }
            auto& renderer = m_engine.GetRenderer();
            for (const auto& [id, mesh] : imported_meshes) {
                (void)id;
                if (renderer.IsMeshValid(mesh) &&
                    !renderer.DestroyMesh(mesh)) {
                    message +=
                        " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            if (!assets.Unload(asset)) {
                message += " Asset cleanup failed: " + assets.GetLastError();
            }
            SetLastError(std::move(message));
            return false;
        };
        if (bytes.size() < 12 || bytes.size() > MaximumGltfAssetBytes ||
            std::to_integer<unsigned char>(bytes[0]) != 'g' ||
            std::to_integer<unsigned char>(bytes[1]) != 'l' ||
            std::to_integer<unsigned char>(bytes[2]) != 'T' ||
            std::to_integer<unsigned char>(bytes[3]) != 'F') {
            return fail_import(
                "Asset is not a valid GLB file or exceeds the 256 MiB import limit.");
        }

        cgltf_options options{};
        const auto parse_result =
            cgltf_parse(&options, bytes.data(), bytes.size(), &document);
        if (parse_result != cgltf_result_success) {
            return fail_import(
                "Could not parse glTF 2.0 binary asset '" + asset_path + "'.");
        }
        if (document->asset.version == nullptr ||
            std::string_view{document->asset.version} != "2.0") {
            return fail_import("Only glTF 2.0 binary assets are supported.");
        }
        for (cgltf_size buffer_index = 0;
             buffer_index < document->buffers_count; ++buffer_index) {
            if (document->buffers[buffer_index].uri != nullptr) {
                return fail_import(
                    "GLB models must contain embedded geometry buffers.");
            }
        }
        if (cgltf_load_buffers(
                &options, document,
                (m_asset_directory / asset_path).string().c_str()) !=
            cgltf_result_success) {
            return fail_import(
                "Could not read the embedded geometry in '" + asset_path + "'.");
        }
        if (cgltf_validate(document) != cgltf_result_success) {
            return fail_import("glTF asset validation failed: " + asset_path);
        }

        auto& renderer = m_engine.GetRenderer();
        std::size_t supported_primitive_count = 0;
        try {
            for (cgltf_size node_index = 0;
                 node_index < document->nodes_count; ++node_index) {
                const auto* node = &document->nodes[node_index];
                if (node->mesh == nullptr) {
                    continue;
                }
                float node_matrix_values[16];
                cgltf_node_transform_world(node, node_matrix_values);
                const glm::mat4 node_transform =
                    glm::make_mat4(node_matrix_values);
                for (cgltf_size primitive_index = 0;
                     primitive_index < node->mesh->primitives_count;
                     ++primitive_index) {
                    const auto& primitive = node->mesh->primitives[primitive_index];
                    if (primitive.type != cgltf_primitive_type_triangles &&
                        primitive.type != cgltf_primitive_type_triangle_strip &&
                        primitive.type != cgltf_primitive_type_triangle_fan) {
                        continue;
                    }
                    const cgltf_accessor* positions = nullptr;
                    for (cgltf_size attribute_index = 0;
                         attribute_index < primitive.attributes_count;
                         ++attribute_index) {
                        const auto& attribute = primitive.attributes[attribute_index];
                        if (attribute.type == cgltf_attribute_type_position &&
                            attribute.index == 0) {
                            positions = attribute.data;
                            break;
                        }
                    }
                    if (positions == nullptr || positions->count < 3 ||
                        positions->count > MaximumGltfPrimitiveVertices) {
                        return fail_import(
                            "glTF triangle primitive has missing or oversized POSITION data.");
                    }

                    const cgltf_size source_index_count =
                        primitive.indices ? primitive.indices->count : positions->count;
                    if (source_index_count < 3 ||
                        source_index_count > MaximumGltfPrimitiveVertices * 3) {
                        return fail_import("glTF primitive index data is invalid.");
                    }
                    std::vector<cgltf_size> source_indices;
                    source_indices.reserve(source_index_count);
                    for (cgltf_size index = 0; index < source_index_count; ++index) {
                        const auto vertex_index = primitive.indices
                            ? cgltf_accessor_read_index(primitive.indices, index)
                            : index;
                        if (vertex_index >= positions->count) {
                            return fail_import(
                                "glTF primitive references a vertex outside POSITION data.");
                        }
                        source_indices.push_back(vertex_index);
                    }

                    std::vector<std::array<float, 3>> transformed_positions(
                        positions->count);
                    for (cgltf_size index = 0; index < positions->count; ++index) {
                        float source_position[3];
                        if (!cgltf_accessor_read_float(
                                positions, index, source_position, 3)) {
                            return fail_import(
                                "Could not decode glTF POSITION accessor.");
                        }
                        const glm::vec4 transformed =
                            node_transform *
                            glm::vec4{
                                source_position[0], source_position[1],
                                source_position[2], 1.0f};
                        if (!std::isfinite(transformed.x) ||
                            !std::isfinite(transformed.y) ||
                            !std::isfinite(transformed.z)) {
                            return fail_import(
                                "glTF node transform contains non-finite positions.");
                        }
                        transformed_positions[index] = {
                            transformed.x, transformed.y, transformed.z};
                    }

                    glm::vec3 base_color{1.0f};
                    if (primitive.material &&
                        primitive.material->has_pbr_metallic_roughness) {
                        const auto& factor =
                            primitive.material->pbr_metallic_roughness
                                .base_color_factor;
                        base_color = {factor[0], factor[1], factor[2]};
                    }
                    if (!std::isfinite(base_color.r) ||
                        !std::isfinite(base_color.g) ||
                        !std::isfinite(base_color.b)) {
                        return fail_import(
                            "glTF material contains a non-finite base color.");
                    }
                    std::vector<Graphics::Vertex3D> vertices;
                    vertices.reserve(std::min<std::size_t>(
                        source_index_count, MaximumGltfExpandedVertices));
                    bool exceeded_vertex_limit = false;
                    const auto append_triangle =
                        [&](cgltf_size first, cgltf_size second,
                            cgltf_size third) {
                            if (vertices.size() >
                                MaximumGltfExpandedVertices - 3) {
                                exceeded_vertex_limit = true;
                                return;
                            }
                            for (const auto index : {first, second, third}) {
                                const auto& position =
                                    transformed_positions[index];
                                vertices.push_back({
                                    {position[0], position[1], position[2]},
                                    base_color});
                            }
                        };
                    if (primitive.type == cgltf_primitive_type_triangles) {
                        if (source_index_count % 3 != 0) {
                            return fail_import(
                                "glTF triangle primitive index count is not divisible by three.");
                        }
                        for (cgltf_size index = 0;
                             index < source_index_count; index += 3) {
                            append_triangle(
                                source_indices[index],
                                source_indices[index + 1],
                                source_indices[index + 2]);
                        }
                    } else if (primitive.type ==
                               cgltf_primitive_type_triangle_strip) {
                        for (cgltf_size index = 0;
                             index + 2 < source_index_count; ++index) {
                            if (index % 2 == 0) {
                                append_triangle(
                                    source_indices[index],
                                    source_indices[index + 1],
                                    source_indices[index + 2]);
                            } else {
                                append_triangle(
                                    source_indices[index + 1],
                                    source_indices[index],
                                    source_indices[index + 2]);
                            }
                        }
                    } else {
                        for (cgltf_size index = 1;
                             index + 1 < source_index_count; ++index) {
                            append_triangle(
                                source_indices[0], source_indices[index],
                                source_indices[index + 1]);
                        }
                    }
                    if (exceeded_vertex_limit) {
                        return fail_import(
                            "glTF primitive exceeds the expanded vertex limit.");
                    }
                    if (vertices.empty()) {
                        continue;
                    }
                    auto asset_id = MakeGltfMeshAssetId(
                        asset_path, node_index, primitive_index);
                    imported_meshes.reserve(imported_meshes.size() + 1);
                    const auto mesh = renderer.CreateMesh(vertices);
                    if (!mesh) {
                        return fail_import(
                            "Could not upload imported glTF geometry: " +
                            renderer.GetLastError());
                    }
                    imported_meshes.emplace_back(
                        std::move(asset_id), mesh);
                    ++supported_primitive_count;
                }
            }
        } catch (const std::exception& exception) {
            return fail_import(
                "Could not import glTF geometry: " +
                std::string{exception.what()});
        }
        if (supported_primitive_count == 0) {
            return fail_import(
                "GLB contains no supported static triangle meshes.");
        }
        cgltf_free(document);
        document = nullptr;
        if (!assets.Unload(asset)) {
            std::string error =
                "Could not release imported GLB data: " + assets.GetLastError();
            for (const auto& [id, mesh] : imported_meshes) {
                (void)id;
                if (renderer.IsMeshValid(mesh) &&
                    !renderer.DestroyMesh(mesh)) {
                    error += " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            SetLastError(std::move(error));
            return false;
        }
        try {
            m_gltf_meshes.reserve(m_gltf_meshes.size() + imported_meshes.size());
            for (const auto& [id, mesh] : imported_meshes) {
                if (!m_gltf_meshes.emplace(id, mesh).second) {
                    throw std::runtime_error(
                        "A glTF mesh asset ID is already registered.");
                }
            }
        } catch (const std::exception& exception) {
            std::string error =
                "Could not cache imported glTF meshes: " +
                std::string{exception.what()};
            for (auto& [id, mesh] : imported_meshes) {
                m_gltf_meshes.erase(id);
                if (renderer.IsMeshValid(mesh) &&
                    !renderer.DestroyMesh(mesh)) {
                    error += " GPU rollback failed: " +
                             renderer.GetLastError();
                }
            }
            SetLastError(std::move(error));
            return false;
        }
        m_loaded_gltf_assets.push_back(asset_path);
        PushOutput(
            "Imported " + asset_path + " (" +
            std::to_string(supported_primitive_count) +
            " static triangle primitive(s)).");
        return true;
    }

    void Editor::CreateEntitiesFromGltfAsset(
        std::string_view asset_path, const glm::vec3& placement_position)
    {
        const auto asset_prefix =
            std::string{GltfAssetPrefix} + std::string{asset_path} + "#";
        std::vector<std::string> asset_ids;
        for (const auto& [asset_id, mesh] : m_gltf_meshes) {
            (void)mesh;
            if (asset_id.starts_with(asset_prefix)) {
                asset_ids.push_back(asset_id);
            }
        }
        std::sort(asset_ids.begin(), asset_ids.end());
        if (asset_ids.empty()) {
            SetLastError(
                "Imported GLB contains no renderable triangle primitives.");
            return;
        }
        auto& world = m_engine.GetWorld();
        std::vector<ECS::Entity> created_entities;
        try {
            for (std::size_t index = 0; index < asset_ids.size(); ++index) {
                const auto mesh = m_gltf_meshes.find(asset_ids[index]);
                if (mesh == m_gltf_meshes.end() ||
                    !m_engine.GetRenderer().IsMeshValid(mesh->second)) {
                    throw std::runtime_error(
                        "Imported glTF GPU mesh is no longer valid.");
                }
                const auto entity = world.CreateEntity(
                    std::filesystem::path{asset_path}.filename().string() +
                    " Part " + std::to_string(index + 1));
                created_entities.push_back(entity);
                world.AddTransform(entity).SetLocalPosition(placement_position);
                world.GetRegistry().Emplace<Graphics::MeshRender>(
                    entity,
                    Graphics::MeshRender{mesh->second, true, asset_ids[index]});
            }
        } catch (const std::exception& exception) {
            for (auto iterator = created_entities.rbegin();
                 iterator != created_entities.rend(); ++iterator) {
                if (!world.DestroyEntity(*iterator)) {
                    SetLastError(
                        "Could not roll back an incomplete GLB import: " +
                        world.GetLastError());
                }
            }
            SetLastError(
                "Could not add glTF model to the scene: " +
                std::string{exception.what()});
            return;
        }
        m_selected_entity = created_entities.back();
        m_scene_mode = SceneMode::ThreeD;
        m_dirty = true;
        PushOutput(
            "Added " + std::to_string(created_entities.size()) +
            " model part(s) from " + std::string{asset_path} + ".");
    }

    void Editor::ResolveGltfMeshes()
    {
        m_gltf_resolution_pending = false;
        auto& registry = m_engine.GetWorld().GetRegistry();
        registry.Each<Transform, Graphics::MeshRender>(
            [this](ECS::Entity, Transform&, Graphics::MeshRender& mesh) {
                std::string_view asset_path;
                if (!GetGltfAssetPath(mesh.asset_id, asset_path)) {
                    return;
                }
                if (!LoadGltfAsset(asset_path)) {
                    return;
                }
                const auto found = m_gltf_meshes.find(mesh.asset_id);
                if (found != m_gltf_meshes.end()) {
                    mesh.mesh = found->second;
                }
            });
    }

} // namespace Stratium::Editor
