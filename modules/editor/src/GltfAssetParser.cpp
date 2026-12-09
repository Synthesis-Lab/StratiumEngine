#include "GltfAssetParser.hpp"

#include <glm/gtc/matrix_inverse.hpp>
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
#include <unordered_map>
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

        std::string MakeGltfTextureAssetId(
            std::string_view asset_path, std::size_t image_index)
        {
            return std::string{GltfAssetPrefix} + std::string{asset_path} +
                   "#texture/" + std::to_string(image_index);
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
        std::unordered_map<
            const cgltf_image*,
            std::shared_ptr<const ImportedGltfTexture>> imported_textures;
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
                    const cgltf_accessor* normals = nullptr;
                    for (cgltf_size attribute_index = 0;
                         attribute_index < primitive.attributes_count;
                         ++attribute_index) {
                        const auto& attribute = primitive.attributes[attribute_index];
                        if (attribute.type == cgltf_attribute_type_position &&
                            attribute.index == 0) {
                            positions = attribute.data;
                        } else if (attribute.type ==
                                       cgltf_attribute_type_normal &&
                                   attribute.index == 0) {
                            normals = attribute.data;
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
                    if (normals != nullptr &&
                        (normals->count != positions->count ||
                         normals->type != cgltf_type_vec3)) {
                        return fail(
                            "glTF NORMAL data must match POSITION as VEC3.");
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

                    glm::vec4 base_color{1.0f};
                    float alpha_cutoff = 0.0f;
                    bool alpha_blended = false;
                    float metallic = 1.0f;
                    float roughness = 1.0f;
                    std::shared_ptr<const ImportedGltfTexture> base_color_texture;
                    const cgltf_accessor* texcoords = nullptr;
                    if (primitive.material) {
                        const auto& material = *primitive.material;
                        if (material.alpha_mode == cgltf_alpha_mode_blend) {
                            alpha_blended = true;
                        }
                        if (material.alpha_mode == cgltf_alpha_mode_mask) {
                            if (!std::isfinite(material.alpha_cutoff) ||
                                material.alpha_cutoff < 0.0f ||
                                material.alpha_cutoff > 1.0f) {
                                return fail(
                                    "glTF material has an invalid alpha cutoff.");
                            }
                            alpha_cutoff = material.alpha_cutoff;
                        }
                        if (material.has_pbr_metallic_roughness) {
                            const auto& pbr = material.pbr_metallic_roughness;
                            if (pbr.metallic_roughness_texture.texture) {
                                return fail(
                                    "glTF metallic-roughness textures are not "
                                    "supported yet.");
                            }
                            metallic = pbr.metallic_factor;
                            roughness = pbr.roughness_factor;
                            base_color = {
                                pbr.base_color_factor[0],
                                pbr.base_color_factor[1],
                                pbr.base_color_factor[2],
                                pbr.base_color_factor[3]};
                            const auto& texture_view = pbr.base_color_texture;
                            if (texture_view.texture) {
                                if (texture_view.texcoord != 0 ||
                                    texture_view.has_transform) {
                                    return fail(
                                        "glTF base-color textures currently support "
                                        "only TEXCOORD_0 without KHR_texture_transform.");
                                }
                                if (texture_view.texture->image == nullptr) {
                                    return fail(
                                        "glTF base-color texture has no embedded image.");
                                }
                                const auto* image = texture_view.texture->image;
                                const auto existing = imported_textures.find(image);
                                if (existing != imported_textures.end()) {
                                    base_color_texture = existing->second;
                                } else {
                                    if (image->uri != nullptr ||
                                        image->buffer_view == nullptr ||
                                        image->mime_type == nullptr ||
                                        std::string_view{image->mime_type} !=
                                            "image/png") {
                                        return fail(
                                            "glTF base-color textures must be embedded "
                                            "PNG images; external and JPEG images are "
                                            "not supported yet.");
                                    }
                                    const auto* image_bytes =
                                        cgltf_buffer_view_data(image->buffer_view);
                                    if (image_bytes == nullptr ||
                                        image->buffer_view->size == 0 ||
                                        image->buffer_view->size >
                                            MaximumGltfAssetBytes) {
                                        return fail(
                                            "glTF embedded base-color PNG data is invalid.");
                                    }
                                    const auto image_index = static_cast<std::size_t>(
                                        image - document->images);
                                    auto texture =
                                        std::make_shared<ImportedGltfTexture>();
                                    texture->asset_id = MakeGltfTextureAssetId(
                                        asset_path, image_index);
                                    const auto* first_byte =
                                        reinterpret_cast<const std::byte*>(
                                            image_bytes);
                                    texture->png_bytes.assign(
                                        first_byte,
                                        first_byte + image->buffer_view->size);
                                    base_color_texture = std::move(texture);
                                    imported_textures.emplace(
                                        image, base_color_texture);
                                }
                                for (cgltf_size attribute_index = 0;
                                     attribute_index <
                                         primitive.attributes_count;
                                     ++attribute_index) {
                                    const auto& attribute =
                                        primitive.attributes[attribute_index];
                                    if (attribute.type ==
                                            cgltf_attribute_type_texcoord &&
                                        attribute.index == 0) {
                                        texcoords = attribute.data;
                                        break;
                                    }
                                }
                                if (texcoords == nullptr ||
                                    texcoords->count != positions->count ||
                                    texcoords->type != cgltf_type_vec2) {
                                    return fail(
                                        "glTF base-color texture requires matching "
                                        "TEXCOORD_0 data.");
                                }
                            }
                        }
                        if (material.normal_texture.texture) {
                            return fail(
                                "glTF normal textures are not supported yet.");
                        }
                    }
                    if (!std::isfinite(base_color.r) ||
                        !std::isfinite(base_color.g) ||
                        !std::isfinite(base_color.b) ||
                        !std::isfinite(base_color.a)) {
                        return fail(
                            "glTF material contains a non-finite base color.");
                    }
                    if (!std::isfinite(metallic) || metallic < 0.0f ||
                        metallic > 1.0f || !std::isfinite(roughness) ||
                        roughness < 0.0f || roughness > 1.0f) {
                        return fail(
                            "glTF metallic and roughness factors must be "
                            "finite values in [0, 1].");
                    }

                    std::vector<glm::vec3> transformed_normals;
                    if (normals != nullptr) {
                        const glm::mat3 node_linear_transform{node_transform};
                        const float determinant =
                            glm::determinant(node_linear_transform);
                        if (!std::isfinite(determinant) ||
                            std::abs(determinant) < 1.0e-8f) {
                            return fail(
                                "glTF node transform cannot safely transform "
                                "NORMAL data.");
                        }
                        const glm::mat3 normal_transform =
                            glm::transpose(glm::inverse(node_linear_transform));
                        transformed_normals.reserve(normals->count);
                        for (cgltf_size index = 0;
                             index < normals->count; ++index) {
                            float source_normal[3];
                            if (!cgltf_accessor_read_float(
                                    normals, index, source_normal, 3) ||
                                !std::isfinite(source_normal[0]) ||
                                !std::isfinite(source_normal[1]) ||
                                !std::isfinite(source_normal[2])) {
                                return fail(
                                    "Could not decode finite glTF NORMAL data.");
                            }
                            glm::vec3 normal = normal_transform *
                                glm::vec3{
                                    source_normal[0], source_normal[1],
                                    source_normal[2]};
                            const float normal_length_squared =
                                glm::dot(normal, normal);
                            if (!std::isfinite(normal_length_squared) ||
                                normal_length_squared < 1.0e-12f) {
                                return fail(
                                    "glTF NORMAL data contains a zero-length "
                                    "or invalid vector.");
                            }
                            transformed_normals.push_back(
                                normal / std::sqrt(normal_length_squared));
                        }
                    }

                    ImportedGltfMesh mesh;
                    mesh.asset_id = MakeGltfMeshAssetId(
                        asset_path, node_index, primitive_index);
                    mesh.base_color_texture = base_color_texture;
                    mesh.alpha_blended = alpha_blended;
                    mesh.vertices.reserve(std::min<std::size_t>(
                        source_index_count, MaximumGltfExpandedVertices));
                    bool exceeded_vertex_limit = false;
                    bool invalid_texcoord_data = false;
                    bool invalid_normal_data = false;
                    const auto append_triangle =
                        [&](cgltf_size first, cgltf_size second,
                            cgltf_size third) {
                            if (mesh.vertices.size() >
                                MaximumGltfExpandedVertices - 3) {
                                exceeded_vertex_limit = true;
                                return;
                            }
                            glm::vec3 face_normal{0.0f, 0.0f, 1.0f};
                            if (transformed_normals.empty()) {
                                const glm::vec3 first_position{
                                    transformed_positions[first][0],
                                    transformed_positions[first][1],
                                    transformed_positions[first][2]};
                                const glm::vec3 second_position{
                                    transformed_positions[second][0],
                                    transformed_positions[second][1],
                                    transformed_positions[second][2]};
                                const glm::vec3 third_position{
                                    transformed_positions[third][0],
                                    transformed_positions[third][1],
                                    transformed_positions[third][2]};
                                const glm::vec3 geometric_normal =
                                    glm::cross(
                                        second_position - first_position,
                                        third_position - first_position);
                                const float normal_length_squared =
                                    glm::dot(
                                        geometric_normal, geometric_normal);
                                if (std::isfinite(normal_length_squared) &&
                                    normal_length_squared > 1.0e-12f) {
                                    face_normal = geometric_normal /
                                        std::sqrt(normal_length_squared);
                                }
                            }
                            for (const auto index : {first, second, third}) {
                                const auto& position =
                                    transformed_positions[index];
                                glm::vec2 uv{0.0f};
                                if (texcoords != nullptr) {
                                    float source_uv[2];
                                    if (!cgltf_accessor_read_float(
                                            texcoords, index, source_uv, 2) ||
                                        !std::isfinite(source_uv[0]) ||
                                        !std::isfinite(source_uv[1])) {
                                        invalid_texcoord_data = true;
                                        return;
                                    }
                                    uv = {source_uv[0], source_uv[1]};
                                }
                                glm::vec3 normal = face_normal;
                                if (!transformed_normals.empty()) {
                                    normal = transformed_normals[index];
                                    if (!std::isfinite(normal.x) ||
                                        !std::isfinite(normal.y) ||
                                        !std::isfinite(normal.z)) {
                                        invalid_normal_data = true;
                                        return;
                                    }
                                }
                                mesh.vertices.push_back({
                                    {position[0], position[1], position[2]},
                                    {base_color.r, base_color.g, base_color.b},
                                    uv,
                                    base_color.a,
                                    alpha_cutoff,
                                    normal,
                                    metallic,
                                    roughness,
                                    1.0f});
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
                    if (invalid_texcoord_data) {
                        return fail(
                            "Could not decode finite glTF TEXCOORD_0 data.");
                    }
                    if (invalid_normal_data) {
                        return fail(
                            "Could not decode finite glTF NORMAL data.");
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
