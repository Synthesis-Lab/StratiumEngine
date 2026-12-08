#include "GltfAssetParser.hpp"

#include <glm/gtc/type_ptr.hpp>

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Stratium::Editor::Detail {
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

    } // namespace

    bool ParseGltfMeshes(
        std::string_view asset_path, std::span<const std::byte> bytes,
        const GltfMeshConsumer& consume_mesh, std::string& error)
    {
        error.clear();

        const auto fail = [&error](std::string message) {
            error = std::move(message);
            return false;
        };
        if (!consume_mesh) {
            return fail("GLB mesh consumer is not configured.");
        }
        if (bytes.size() < 12 || bytes.size() > MaximumGltfAssetBytes ||
            std::to_integer<unsigned char>(bytes[0]) != 'g' ||
            std::to_integer<unsigned char>(bytes[1]) != 'l' ||
            std::to_integer<unsigned char>(bytes[2]) != 'T' ||
            std::to_integer<unsigned char>(bytes[3]) != 'F') {
            return fail(
                "Asset is not a valid GLB file or exceeds the 256 MiB import limit.");
        }

        cgltf_options options{};
        cgltf_data* raw_document = nullptr;
        if (cgltf_parse(
                &options, bytes.data(), bytes.size(), &raw_document) !=
            cgltf_result_success) {
            return fail(
                "Could not parse glTF 2.0 binary asset '" +
                std::string{asset_path} + "'.");
        }
        std::unique_ptr<cgltf_data, decltype(&cgltf_free)> document{
            raw_document, &cgltf_free};
        if (document->asset.version == nullptr ||
            std::string_view{document->asset.version} != "2.0") {
            return fail("Only glTF 2.0 binary assets are supported.");
        }
        for (cgltf_size buffer_index = 0;
             buffer_index < document->buffers_count; ++buffer_index) {
            if (document->buffers[buffer_index].uri != nullptr) {
                return fail(
                    "GLB models must contain embedded geometry buffers.");
            }
        }
        if (cgltf_load_buffers(&options, document.get(), nullptr) !=
            cgltf_result_success) {
            return fail(
                "Could not read the embedded geometry in '" +
                std::string{asset_path} + "'.");
        }
        if (cgltf_validate(document.get()) != cgltf_result_success) {
            return fail(
                "glTF asset validation failed: " + std::string{asset_path});
        }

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
                        return fail(
                            "glTF triangle primitive has missing or oversized POSITION data.");
                    }

                    const cgltf_size source_index_count =
                        primitive.indices ? primitive.indices->count : positions->count;
                    if (source_index_count < 3 ||
                        source_index_count > MaximumGltfPrimitiveVertices * 3) {
                        return fail("glTF primitive index data is invalid.");
                    }
                    std::vector<cgltf_size> source_indices;
                    source_indices.reserve(source_index_count);
                    for (cgltf_size index = 0; index < source_index_count; ++index) {
                        const auto vertex_index = primitive.indices
                            ? cgltf_accessor_read_index(primitive.indices, index)
                            : index;
                        if (vertex_index >= positions->count) {
                            return fail(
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
                            return fail(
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
                            return fail(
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
                        return fail(
                            "glTF material contains a non-finite base color.");
                    }

                    ImportedGltfMesh mesh;
                    mesh.asset_id = MakeGltfMeshAssetId(
                        asset_path, node_index, primitive_index);
                    mesh.vertices.reserve(std::min<std::size_t>(
                        source_index_count, MaximumGltfExpandedVertices));
                    bool exceeded_vertex_limit = false;
                    const auto append_triangle =
                        [&](cgltf_size first, cgltf_size second,
                            cgltf_size third) {
                            if (mesh.vertices.size() >
                                MaximumGltfExpandedVertices - 3) {
                                exceeded_vertex_limit = true;
                                return;
                            }
                            for (const auto index : {first, second, third}) {
                                const auto& position =
                                    transformed_positions[index];
                                mesh.vertices.push_back({
                                    {position[0], position[1], position[2]},
                                    base_color});
                            }
                        };
                    if (primitive.type == cgltf_primitive_type_triangles) {
                        if (source_index_count % 3 != 0) {
                            return fail(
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
                        return fail(
                            "glTF primitive exceeds the expanded vertex limit.");
                    }
                    if (!mesh.vertices.empty()) {
                        if (!consume_mesh(std::move(mesh), error)) {
                            if (error.empty()) {
                                error = "Could not consume imported glTF mesh.";
                            }
                            return false;
                        }
                        ++supported_primitive_count;
                    }
                }
            }
        } catch (const std::exception& exception) {
            return fail(
                "Could not import glTF geometry: " +
                std::string{exception.what()});
        }
        if (supported_primitive_count == 0) {
            return fail("GLB contains no supported static triangle meshes.");
        }
        return true;
    }

} // namespace Stratium::Editor::Detail
