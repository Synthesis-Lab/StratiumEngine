#include "GltfModelParser.hpp"

#include <cgltf.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Stratium::Assets::Detail {
    namespace {

        constexpr std::size_t MaximumGltfAssetBytes = 256u * 1024u * 1024u;
        constexpr std::size_t MaximumAccessorFloats = 80u * 1024u * 1024u;
        constexpr std::size_t MaximumPrimitiveVertices = 5u * 1024u * 1024u;

        struct AssetFileContext {
            AssetManager* asset_manager = nullptr;
            std::string last_error;
        };

        bool DecodeUriPath(std::string_view input, std::string& output)
        {
            output.clear();
            output.reserve(input.size());
            const auto hex_value = [](char character) -> int {
                if (character >= '0' && character <= '9') {
                    return character - '0';
                }
                if (character >= 'a' && character <= 'f') {
                    return character - 'a' + 10;
                }
                if (character >= 'A' && character <= 'F') {
                    return character - 'A' + 10;
                }
                return -1;
            };

            for (std::size_t index = 0; index < input.size(); ++index) {
                if (input[index] != '%') {
                    if (input[index] == '\0') {
                        return false;
                    }
                    output.push_back(input[index]);
                    continue;
                }
                if (index + 2 >= input.size()) {
                    return false;
                }
                const int high = hex_value(input[index + 1]);
                const int low = hex_value(input[index + 2]);
                if (high < 0 || low < 0) {
                    return false;
                }
                const char decoded = static_cast<char>((high << 4) | low);
                if (decoded == '\0') {
                    return false;
                }
                output.push_back(decoded);
                index += 2;
            }
            return true;
        }

        cgltf_result ReadAssetFile(
            const cgltf_memory_options*, const cgltf_file_options* file_options,
            const char* path, cgltf_size* size, void** data)
        {
            if (file_options == nullptr || path == nullptr || size == nullptr ||
                data == nullptr) {
                return cgltf_result_invalid_options;
            }
            auto* context = static_cast<AssetFileContext*>(file_options->user_data);
            if (context == nullptr || context->asset_manager == nullptr) {
                return cgltf_result_invalid_options;
            }
            std::string decoded_path;
            if (!DecodeUriPath(path, decoded_path)) {
                context->last_error = "External glTF resource URI is malformed.";
                return cgltf_result_invalid_gltf;
            }
            const auto handle = context->asset_manager->Load(decoded_path);
            if (!handle) {
                context->last_error = "Could not load external glTF resource '" +
                    decoded_path + "': " + context->asset_manager->GetLastError();
                return cgltf_result_file_not_found;
            }
            const auto* asset = context->asset_manager->Get(handle);
            if (asset == nullptr) {
                context->last_error =
                    "Loaded external glTF resource could not be accessed.";
                context->asset_manager->Unload(handle);
                return cgltf_result_io_error;
            }
            const auto bytes = asset->GetBytes();
            if (bytes.size() > MaximumGltfAssetBytes) {
                context->last_error =
                    "External glTF resource exceeds the 256 MiB import limit.";
                context->asset_manager->Unload(handle);
                return cgltf_result_data_too_short;
            }
            void* copy = std::malloc(bytes.size());
            if (copy == nullptr && !bytes.empty()) {
                context->last_error =
                    "Could not allocate memory for an external glTF resource.";
                context->asset_manager->Unload(handle);
                return cgltf_result_out_of_memory;
            }
            if (!bytes.empty()) {
                std::memcpy(copy, bytes.data(), bytes.size());
            }
            if (!context->asset_manager->Unload(handle)) {
                std::free(copy);
                context->last_error = "Could not release external glTF resource: " +
                    context->asset_manager->GetLastError();
                return cgltf_result_io_error;
            }
            *size = bytes.size();
            *data = copy;
            return cgltf_result_success;
        }

        void ReleaseAssetFile(
            const cgltf_memory_options*, const cgltf_file_options*, void* data)
        {
            std::free(data);
        }

        bool DecodeBase64(
            std::string_view source, std::vector<std::byte>& destination)
        {
            destination.clear();
            std::uint32_t accumulator = 0;
            int bit_count = 0;
            bool padding_seen = false;
            for (const char character : source) {
                if (character == '=') {
                    padding_seen = true;
                    continue;
                }
                if (character == ' ' || character == '\r' ||
                    character == '\n' || character == '\t') {
                    continue;
                }
                if (padding_seen) {
                    return false;
                }
                int value = -1;
                if (character >= 'A' && character <= 'Z') {
                    value = character - 'A';
                } else if (character >= 'a' && character <= 'z') {
                    value = character - 'a' + 26;
                } else if (character >= '0' && character <= '9') {
                    value = character - '0' + 52;
                } else if (character == '+') {
                    value = 62;
                } else if (character == '/') {
                    value = 63;
                }
                if (value < 0) {
                    return false;
                }
                accumulator = (accumulator << 6) | static_cast<std::uint32_t>(value);
                bit_count += 6;
                if (bit_count >= 8) {
                    bit_count -= 8;
                    destination.push_back(static_cast<std::byte>(
                        (accumulator >> bit_count) & 0xFFu));
                    if (destination.size() > MaximumGltfAssetBytes) {
                        return false;
                    }
                }
            }
            return bit_count < 6 &&
                (bit_count == 0 || (accumulator & ((1u << bit_count) - 1u)) == 0u);
        }

        std::string DetectImageMimeType(
            const cgltf_image& image, std::string_view uri,
            std::span<const std::byte> bytes)
        {
            if (image.mime_type != nullptr) {
                return image.mime_type;
            }
            if (bytes.size() >= 8 &&
                bytes[0] == std::byte{0x89} && bytes[1] == std::byte{'P'} &&
                bytes[2] == std::byte{'N'} && bytes[3] == std::byte{'G'}) {
                return "image/png";
            }
            if (bytes.size() >= 3 && bytes[0] == std::byte{0xFF} &&
                bytes[1] == std::byte{0xD8} && bytes[2] == std::byte{0xFF}) {
                return "image/jpeg";
            }
            auto extension = std::filesystem::path{uri}.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (extension == ".png") {
                return "image/png";
            }
            if (extension == ".jpg" || extension == ".jpeg") {
                return "image/jpeg";
            }
            return {};
        }

        bool LoadImageBytes(
            AssetManager& asset_manager, std::string_view asset_path,
            const cgltf_image& image, std::size_t image_index,
            TextureReference& texture, std::string& error)
        {
            std::string source_uri;
            if (image.uri != nullptr) {
                source_uri = image.uri;
                if (std::string_view{image.uri}.starts_with("data:")) {
                    const std::string_view data_uri{image.uri};
                    const auto comma = data_uri.find(',');
                    if (comma == std::string_view::npos ||
                        data_uri.substr(0, comma).find(";base64") ==
                            std::string_view::npos) {
                        error = "glTF image data URI must use base64 encoding.";
                        return false;
                    }
                    const auto colon = data_uri.find(':');
                    const auto semicolon = data_uri.find(';', colon + 1);
                    if (semicolon == std::string_view::npos) {
                        error = "glTF image data URI has no MIME type.";
                        return false;
                    }
                    texture.mime_type = std::string{
                        data_uri.substr(colon + 1, semicolon - colon - 1)};
                    if (!DecodeBase64(data_uri.substr(comma + 1),
                            texture.encoded_bytes)) {
                        error = "glTF image data URI contains invalid base64 data.";
                        return false;
                    }
                } else {
                    std::string decoded_uri;
                    if (!DecodeUriPath(image.uri, decoded_uri)) {
                        error = "glTF image URI is malformed.";
                        return false;
                    }
                    const std::filesystem::path uri_path{decoded_uri};
                    if (uri_path.is_absolute() || uri_path.has_root_name() ||
                        decoded_uri.find(':') != std::string::npos) {
                        error = "glTF image URI must be a project-relative path.";
                        return false;
                    }
                    const auto relative_path =
                        (std::filesystem::path{asset_path}.parent_path() / uri_path)
                            .generic_string();
                    const auto handle = asset_manager.Load(relative_path);
                    if (!handle) {
                        error = "Could not load external glTF image '" +
                            decoded_uri + "': " + asset_manager.GetLastError();
                        return false;
                    }
                    const auto* asset = asset_manager.Get(handle);
                    if (asset == nullptr) {
                        error = "Loaded external glTF image could not be accessed.";
                        asset_manager.Unload(handle);
                        return false;
                    }
                    const auto bytes = asset->GetBytes();
                    if (bytes.size() > MaximumGltfAssetBytes) {
                        error = "External glTF image exceeds the 256 MiB import limit.";
                        asset_manager.Unload(handle);
                        return false;
                    }
                    texture.encoded_bytes.assign(bytes.begin(), bytes.end());
                    if (!asset_manager.Unload(handle)) {
                        error = "Could not release external glTF image: " +
                            asset_manager.GetLastError();
                        return false;
                    }
                    source_uri = std::move(decoded_uri);
                }
            } else if (image.buffer_view != nullptr) {
                const auto* data = cgltf_buffer_view_data(image.buffer_view);
                if (data == nullptr || image.buffer_view->size == 0 ||
                    image.buffer_view->size > MaximumGltfAssetBytes) {
                    error = "glTF embedded image buffer view is empty or invalid.";
                    return false;
                }
                const auto* first = reinterpret_cast<const std::byte*>(data);
                texture.encoded_bytes.assign(
                    first, first + image.buffer_view->size);
                source_uri = "gltf-image:" + std::to_string(image_index);
            } else {
                error = "glTF image has neither a URI nor a buffer view.";
                return false;
            }

            if (texture.mime_type.empty()) {
                texture.mime_type = DetectImageMimeType(
                    image, source_uri, texture.encoded_bytes);
            }
            if (texture.mime_type != "image/png" &&
                texture.mime_type != "image/jpeg") {
                error = "Unsupported glTF core image MIME type: " +
                    (texture.mime_type.empty() ? std::string{"(unknown)"} :
                        texture.mime_type) + ". Only PNG and JPEG are supported.";
                return false;
            }
            if (texture.encoded_bytes.empty()) {
                error = "glTF image data is empty.";
                return false;
            }
            texture.uri = std::move(source_uri);
            return true;
        }

        std::uint32_t PointerIndex(
            const cgltf_node* pointer, const cgltf_node* array, cgltf_size count)
        {
            for (cgltf_size index = 0; index < count; ++index) {
                if (pointer == &array[index]) {
                    return static_cast<std::uint32_t>(index);
                }
            }
            return InvalidModelIndex;
        }

        std::uint32_t PointerIndex(
            const cgltf_mesh* pointer, const cgltf_mesh* array, cgltf_size count)
        {
            for (cgltf_size index = 0; index < count; ++index) {
                if (pointer == &array[index]) {
                    return static_cast<std::uint32_t>(index);
                }
            }
            return InvalidModelIndex;
        }

        std::uint32_t PointerIndex(
            const cgltf_skin* pointer, const cgltf_skin* array, cgltf_size count)
        {
            for (cgltf_size index = 0; index < count; ++index) {
                if (pointer == &array[index]) {
                    return static_cast<std::uint32_t>(index);
                }
            }
            return InvalidModelIndex;
        }

        std::uint32_t PointerIndex(
            const cgltf_image* pointer, const cgltf_image* array, cgltf_size count)
        {
            for (cgltf_size index = 0; index < count; ++index) {
                if (pointer == &array[index]) {
                    return static_cast<std::uint32_t>(index);
                }
            }
            return InvalidModelIndex;
        }

        std::uint32_t PointerIndex(
            const cgltf_animation_sampler* pointer,
            const cgltf_animation_sampler* array, cgltf_size count)
        {
            for (cgltf_size index = 0; index < count; ++index) {
                if (pointer == &array[index]) {
                    return static_cast<std::uint32_t>(index);
                }
            }
            return InvalidModelIndex;
        }

        const cgltf_attribute* FindAttribute(
            const cgltf_primitive& primitive, std::string_view name)
        {
            for (cgltf_size index = 0; index < primitive.attributes_count; ++index) {
                const auto& attribute = primitive.attributes[index];
                if (attribute.name != nullptr && name == attribute.name) {
                    return &attribute;
                }
            }
            return nullptr;
        }

        bool ReadAccessorFloats(
            const cgltf_accessor* accessor, std::vector<float>& values,
            std::string_view label, std::string& error)
        {
            if (accessor == nullptr) {
                error = "Missing glTF accessor for " + std::string{label} + ".";
                return false;
            }
            const auto components = cgltf_num_components(accessor->type);
            if (components == 0 || accessor->count >
                    MaximumAccessorFloats / components) {
                error = "glTF accessor for " + std::string{label} +
                    " exceeds the supported data limit.";
                return false;
            }
            const auto float_count = accessor->count * components;
            values.resize(float_count);
            if (cgltf_accessor_unpack_floats(
                    accessor, values.data(), float_count) != float_count) {
                error = "Could not decode glTF accessor for " +
                    std::string{label} + ".";
                return false;
            }
            if (!std::all_of(values.begin(), values.end(),
                    [](float value) { return std::isfinite(value); })) {
                error = "glTF accessor for " + std::string{label} +
                    " contains non-finite values.";
                return false;
            }
            return true;
        }

        const cgltf_accessor* GetAttributeAccessor(
            const cgltf_primitive& primitive, std::string_view name)
        {
            const auto* attribute = FindAttribute(primitive, name);
            return attribute == nullptr ? nullptr : attribute->data;
        }

        bool ReadVertexAttribute(
            const cgltf_accessor* accessor, cgltf_size vertex_count,
            cgltf_type expected_type, std::string_view label,
            std::vector<float>& values, std::string& error)
        {
            if (accessor == nullptr) {
                return true;
            }
            if (accessor->type != expected_type ||
                accessor->count != vertex_count) {
                error = "glTF " + std::string{label} +
                    " attribute must match POSITION vertex count and type.";
                return false;
            }
            return ReadAccessorFloats(accessor, values, label, error);
        }

        bool ValidateAttributeIndices(
            const cgltf_primitive& primitive, std::string& error)
        {
            constexpr std::array<std::string_view, 3> IndexedSemantics{
                "TEXCOORD_", "JOINTS_", "WEIGHTS_"};
            for (cgltf_size attribute_index = 0;
                 attribute_index < primitive.attributes_count; ++attribute_index) {
                const auto* name = primitive.attributes[attribute_index].name;
                if (name == nullptr) {
                    continue;
                }
                const std::string_view semantic{name};
                for (std::size_t semantic_index = 0;
                     semantic_index < IndexedSemantics.size(); ++semantic_index) {
                    const auto prefix = IndexedSemantics[semantic_index];
                    if (!semantic.starts_with(prefix)) {
                        continue;
                    }
                    std::uint32_t set = 0;
                    const auto suffix = semantic.substr(prefix.size());
                    const auto [end, result] = std::from_chars(
                        suffix.data(), suffix.data() + suffix.size(), set);
                    if (result != std::errc{} ||
                        end != suffix.data() + suffix.size()) {
                        error = "glTF vertex attribute has an invalid semantic index.";
                        return false;
                    }
                    const auto maximum = semantic_index == 0 ? 8u : 2u;
                    if (set >= maximum) {
                        error = "glTF vertex attribute '" +
                            std::string{semantic} +
                            "' exceeds the supported attribute-set limit.";
                        return false;
                    }
                }
            }
            return true;
        }

        bool AssignTexture(
            const cgltf_texture_view& source, std::uint32_t& texture_index,
            std::uint32_t& texcoord, const cgltf_data& document,
            std::string_view label, std::string& error)
        {
            if (source.texture == nullptr) {
                texture_index = InvalidModelIndex;
                return true;
            }
            if (source.has_transform) {
                error = "Unsupported glTF extension: KHR_texture_transform.";
                return false;
            }
            if (source.texcoord < 0 || source.texcoord >= 8) {
                error = "glTF " + std::string{label} +
                    " texture uses an unsupported TEXCOORD set.";
                return false;
            }
            texture_index = InvalidModelIndex;
            for (cgltf_size index = 0; index < document.textures_count; ++index) {
                if (source.texture == &document.textures[index]) {
                    texture_index = static_cast<std::uint32_t>(index);
                    break;
                }
            }
            if (texture_index == InvalidModelIndex) {
                error = "glTF " + std::string{label} +
                    " references a texture outside the document.";
                return false;
            }
            texcoord = static_cast<std::uint32_t>(source.texcoord);
            return true;
        }

        bool DecodePrimitive(
            const cgltf_primitive& source, std::string_view asset_path,
            std::string_view mesh_name,
            std::size_t mesh_index, std::size_t primitive_index,
            const cgltf_data& document, const std::vector<std::uint32_t>& material_indices,
            ModelPrimitive& destination, std::string& error)
        {
            if (!ValidateAttributeIndices(source, error)) {
                return false;
            }
            const auto* positions = GetAttributeAccessor(source, "POSITION");
            if (positions == nullptr || positions->type != cgltf_type_vec3 ||
                positions->count < 1 ||
                positions->count > MaximumPrimitiveVertices) {
                error = "glTF mesh primitive has missing or oversized POSITION data.";
                return false;
            }
            const auto vertex_count = positions->count;
            std::vector<float> position_values;
            if (!ReadAccessorFloats(positions, position_values, "POSITION", error)) {
                return false;
            }

            const auto* normals = GetAttributeAccessor(source, "NORMAL");
            const auto* tangents = GetAttributeAccessor(source, "TANGENT");
            const auto* colors = GetAttributeAccessor(source, "COLOR_0");
            std::vector<float> normal_values;
            std::vector<float> tangent_values;
            std::vector<float> color_values;
            if (!ReadVertexAttribute(
                    normals, vertex_count, cgltf_type_vec3, "NORMAL",
                    normal_values, error) ||
                !ReadVertexAttribute(
                    tangents, vertex_count, cgltf_type_vec4, "TANGENT",
                    tangent_values, error)) {
                return false;
            }
            if (colors != nullptr &&
                ((colors->type != cgltf_type_vec3 &&
                  colors->type != cgltf_type_vec4) ||
                 colors->count != vertex_count)) {
                error = "glTF COLOR_0 must be VEC3 or VEC4 and match POSITION.";
                return false;
            }
            if (colors != nullptr &&
                !ReadAccessorFloats(colors, color_values, "COLOR_0", error)) {
                return false;
            }

            std::array<std::vector<float>, 8> texcoord_values;
            for (std::uint32_t set = 0; set < texcoord_values.size(); ++set) {
                const std::string attribute_name =
                    "TEXCOORD_" + std::to_string(set);
                if (!ReadVertexAttribute(
                        GetAttributeAccessor(source, attribute_name),
                        vertex_count, cgltf_type_vec2, attribute_name,
                        texcoord_values[set], error)) {
                    return false;
                }
                if (!texcoord_values[set].empty()) {
                    destination.texcoord_set_mask |=
                        static_cast<std::uint8_t>(1u << set);
                }
            }

            destination.name = source.material != nullptr &&
                source.material->name != nullptr
                ? source.material->name
                : (mesh_name.empty() ? "mesh" : std::string{mesh_name});
            destination.asset_id = "gltf://" + std::string{asset_path} + "#" +
                std::to_string(mesh_index) + "/" +
                std::to_string(primitive_index);
            destination.material_index = InvalidModelIndex;
            if (source.material != nullptr) {
                for (std::size_t index = 0; index < material_indices.size(); ++index) {
                    if (material_indices[index] == InvalidModelIndex) {
                        continue;
                    }
                    if (&document.materials[index] == source.material) {
                        destination.material_index = material_indices[index];
                        break;
                    }
                }
                destination.alpha_blended =
                    source.material->alpha_mode == cgltf_alpha_mode_blend;
            }
            switch (source.type) {
            case cgltf_primitive_type_points:
                destination.mode = ModelPrimitiveMode::Points;
                break;
            case cgltf_primitive_type_lines:
                destination.mode = ModelPrimitiveMode::Lines;
                break;
            case cgltf_primitive_type_line_loop:
                destination.mode = ModelPrimitiveMode::LineLoop;
                break;
            case cgltf_primitive_type_line_strip:
                destination.mode = ModelPrimitiveMode::LineStrip;
                break;
            case cgltf_primitive_type_triangles:
                destination.mode = ModelPrimitiveMode::Triangles;
                break;
            case cgltf_primitive_type_triangle_strip:
                destination.mode = ModelPrimitiveMode::TriangleStrip;
                break;
            case cgltf_primitive_type_triangle_fan:
                destination.mode = ModelPrimitiveMode::TriangleFan;
                break;
            default:
                error = "glTF primitive uses an unsupported topology.";
                return false;
            }

            destination.vertices.resize(vertex_count);
            for (cgltf_size vertex_index = 0; vertex_index < vertex_count;
                 ++vertex_index) {
                auto& vertex = destination.vertices[vertex_index];
                const auto position_offset = vertex_index * 3;
                vertex.position = {
                    position_values[position_offset],
                    position_values[position_offset + 1],
                    position_values[position_offset + 2]};
                if (normals != nullptr) {
                    const auto offset = vertex_index * 3;
                    vertex.normal = {
                        normal_values[offset], normal_values[offset + 1],
                        normal_values[offset + 2]};
                }
                if (tangents != nullptr) {
                    const auto offset = vertex_index * 4;
                    vertex.tangent = {
                        tangent_values[offset], tangent_values[offset + 1],
                        tangent_values[offset + 2], tangent_values[offset + 3]};
                }
                if (colors != nullptr) {
                    const auto components = cgltf_num_components(colors->type);
                    const auto offset = vertex_index * components;
                    vertex.color0 = {
                        color_values[offset], color_values[offset + 1],
                        color_values[offset + 2],
                        components == 4 ? color_values[offset + 3] : 1.0f};
                    vertex.color = glm::vec3{vertex.color0};
                    vertex.alpha = vertex.color0.a;
                }
                for (std::uint32_t set = 0; set < 8; ++set) {
                    if (texcoord_values[set].empty()) {
                        continue;
                    }
                    const auto offset = vertex_index * 2;
                    vertex.texcoords[set] = {
                        texcoord_values[set][offset],
                        texcoord_values[set][offset + 1]};
                }
                vertex.uv = vertex.texcoords[0];

                for (std::uint32_t set = 0; set < 2; ++set) {
                    const std::string joints_name =
                        "JOINTS_" + std::to_string(set);
                    const std::string weights_name =
                        "WEIGHTS_" + std::to_string(set);
                    const auto* joints = GetAttributeAccessor(source, joints_name);
                    const auto* weights = GetAttributeAccessor(source, weights_name);
                    if ((joints == nullptr) != (weights == nullptr)) {
                        error = "glTF skin attributes require matching JOINTS_n and WEIGHTS_n.";
                        return false;
                    }
                    if (joints == nullptr) {
                        continue;
                    }
                    if (joints->type != cgltf_type_vec4 ||
                        weights->type != cgltf_type_vec4 ||
                        joints->count != vertex_count ||
                        weights->count != vertex_count) {
                        error = "glTF JOINTS_n and WEIGHTS_n must be matching VEC4 attributes.";
                        return false;
                    }
                    cgltf_uint joint_values[4]{};
                    float weight_values[4]{};
                    if (!cgltf_accessor_read_uint(
                            joints, vertex_index, joint_values, 4) ||
                        !cgltf_accessor_read_float(
                            weights, vertex_index, weight_values, 4)) {
                        error = "Could not decode glTF joint or weight attributes.";
                        return false;
                    }
                    for (std::uint32_t component = 0; component < 4; ++component) {
                        const auto slot = set * 4 + component;
                        if (!std::isfinite(weight_values[component]) ||
                            weight_values[component] < 0.0f) {
                            error = "glTF skin weights must be finite and non-negative.";
                            return false;
                        }
                        vertex.joints[slot] = joint_values[component];
                        vertex.weights[slot] = weight_values[component];
                    }
                }
            }

            if (source.indices != nullptr) {
                if (source.indices->type != cgltf_type_scalar ||
                    source.indices->count > MaximumPrimitiveVertices * 3) {
                    error = "glTF primitive index accessor is invalid or too large.";
                    return false;
                }
                destination.indices.reserve(source.indices->count);
                for (cgltf_size index = 0; index < source.indices->count; ++index) {
                    const auto value = cgltf_accessor_read_index(source.indices, index);
                    if (value >= vertex_count ||
                        value > std::numeric_limits<std::uint32_t>::max()) {
                        error = "glTF primitive index references a vertex outside POSITION data.";
                        return false;
                    }
                    destination.indices.push_back(static_cast<std::uint32_t>(value));
                }
            } else {
                destination.indices.reserve(vertex_count);
                for (cgltf_size index = 0; index < vertex_count; ++index) {
                    destination.indices.push_back(static_cast<std::uint32_t>(index));
                }
            }

            if (normals == nullptr &&
                destination.mode != ModelPrimitiveMode::Points &&
                destination.mode != ModelPrimitiveMode::Lines &&
                destination.mode != ModelPrimitiveMode::LineLoop &&
                destination.mode != ModelPrimitiveMode::LineStrip) {
                std::vector<glm::vec3> accumulated_normals(vertex_count, glm::vec3{0.0f});
                const auto accumulate_face = [&](
                    std::uint32_t first, std::uint32_t second,
                    std::uint32_t third) {
                    const auto edge_a = destination.vertices[second].position -
                        destination.vertices[first].position;
                    const auto edge_b = destination.vertices[third].position -
                        destination.vertices[first].position;
                    const auto normal = glm::cross(edge_a, edge_b);
                    if (std::isfinite(normal.x) && std::isfinite(normal.y) &&
                        std::isfinite(normal.z)) {
                        accumulated_normals[first] += normal;
                        accumulated_normals[second] += normal;
                        accumulated_normals[third] += normal;
                    }
                };
                if (destination.mode == ModelPrimitiveMode::Triangles) {
                    for (std::size_t index = 0;
                         index + 2 < destination.indices.size(); index += 3) {
                        accumulate_face(
                            destination.indices[index],
                            destination.indices[index + 1],
                            destination.indices[index + 2]);
                    }
                } else if (destination.mode == ModelPrimitiveMode::TriangleStrip) {
                    for (std::size_t index = 2;
                         index < destination.indices.size(); ++index) {
                        if (index % 2 == 0) {
                            accumulate_face(
                                destination.indices[index - 2],
                                destination.indices[index - 1],
                                destination.indices[index]);
                        } else {
                            accumulate_face(
                                destination.indices[index - 1],
                                destination.indices[index - 2],
                                destination.indices[index]);
                        }
                    }
                } else {
                    for (std::size_t index = 2;
                         index < destination.indices.size(); ++index) {
                        accumulate_face(
                            destination.indices.front(),
                            destination.indices[index - 1],
                            destination.indices[index]);
                    }
                }
                for (std::size_t vertex_index = 0;
                     vertex_index < destination.vertices.size(); ++vertex_index) {
                    const auto length = glm::length(accumulated_normals[vertex_index]);
                    if (std::isfinite(length) && length > 1.0e-8f) {
                        destination.vertices[vertex_index].normal =
                            accumulated_normals[vertex_index] / length;
                    }
                }
            }

            destination.morph_targets.resize(source.targets_count);
            destination.morph_target_names.resize(source.targets_count);
            for (cgltf_size target_index = 0; target_index < source.targets_count;
                 ++target_index) {
                if (target_index < document.meshes[mesh_index].target_names_count &&
                    document.meshes[mesh_index].target_names[target_index] != nullptr) {
                    destination.morph_target_names[target_index] =
                        document.meshes[mesh_index].target_names[target_index];
                }
                const auto& target_source = source.targets[target_index];
                auto& target = destination.morph_targets[target_index];
                const auto decode_delta = [&](std::string_view attribute_name,
                                              std::vector<glm::vec3>& output) {
                    const cgltf_accessor* accessor = nullptr;
                    for (cgltf_size attribute_index = 0;
                         attribute_index < target_source.attributes_count;
                         ++attribute_index) {
                        const auto& item = target_source.attributes[attribute_index];
                        if (item.name != nullptr && attribute_name == item.name) {
                            accessor = item.data;
                            break;
                        }
                    }
                    if (accessor == nullptr) {
                        return true;
                    }
                    std::vector<float> values;
                    if (accessor->type != cgltf_type_vec3 ||
                        accessor->count != vertex_count ||
                        !ReadAccessorFloats(accessor, values, attribute_name, error)) {
                        if (error.empty()) {
                            error = "glTF morph target attribute must be VEC3 and match POSITION.";
                        }
                        return false;
                    }
                    output.resize(vertex_count);
                    for (cgltf_size index = 0; index < vertex_count; ++index) {
                        const auto offset = index * 3;
                        output[index] = {
                            values[offset], values[offset + 1], values[offset + 2]};
                    }
                    return true;
                };
                if (!decode_delta("POSITION", target.position_deltas) ||
                    !decode_delta("NORMAL", target.normal_deltas) ||
                    !decode_delta("TANGENT", target.tangent_deltas)) {
                    return false;
                }
            }
            return true;
        }

        bool ParseDocument(
            AssetManager& asset_manager, std::string_view asset_path,
            std::span<const std::byte> bytes, ModelAsset& model,
            std::string& error)
        {
            AssetFileContext file_context{&asset_manager};
            cgltf_options options{};
            options.file.read = &ReadAssetFile;
            options.file.release = &ReleaseAssetFile;
            options.file.user_data = &file_context;
            cgltf_data* raw_document = nullptr;
            const auto parse_result = cgltf_parse(
                &options, bytes.data(), bytes.size(), &raw_document);
            if (parse_result != cgltf_result_success) {
                error = "Could not parse glTF 2.0 asset '" +
                    std::string{asset_path} + "'.";
                return false;
            }
            std::unique_ptr<cgltf_data, decltype(&cgltf_free)> document{
                raw_document, &cgltf_free};
            if (document->asset.version == nullptr ||
                std::string_view{document->asset.version} != "2.0") {
                error = "Only glTF 2.0 assets are supported.";
                return false;
            }
            if (document->extensions_used_count > 0) {
                const char* extension = document->extensions_used[0];
                error = "Unsupported glTF extension: " + std::string{
                    extension == nullptr ? "(unnamed)" : extension};
                return false;
            }
            const std::string asset_path_string{asset_path};
            if (cgltf_load_buffers(
                    &options, document.get(), asset_path_string.c_str()) !=
                cgltf_result_success) {
                error = file_context.last_error.empty()
                    ? "Could not load glTF buffers for '" +
                        std::string{asset_path} + "'."
                    : file_context.last_error;
                return false;
            }
            if (cgltf_validate(document.get()) != cgltf_result_success) {
                error = "glTF validation failed for '" +
                    std::string{asset_path} + "'.";
                return false;
            }

            ModelAsset result;
            result.primitives.clear();
            std::vector<std::uint32_t> material_indices(document->materials_count);
            for (cgltf_size index = 0; index < document->materials_count; ++index) {
                material_indices[index] = static_cast<std::uint32_t>(index);
            }

            std::unordered_map<const cgltf_image*, TextureReference> images;
            result.textures.reserve(document->textures_count);
            for (cgltf_size texture_index = 0;
                 texture_index < document->textures_count; ++texture_index) {
                const auto& texture = document->textures[texture_index];
                if (texture.image == nullptr) {
                    error = "glTF texture has no core image source.";
                    return false;
                }
                auto image = images.find(texture.image);
                if (image == images.end()) {
                    TextureReference reference;
                    const auto image_index = PointerIndex(
                        texture.image, document->images, document->images_count);
                    if (image_index == InvalidModelIndex ||
                        !LoadImageBytes(
                            asset_manager, asset_path, *texture.image,
                            image_index, reference, error)) {
                        if (error.empty()) {
                            error = "glTF texture references an image outside the document.";
                        }
                        return false;
                    }
                    image = images.emplace(texture.image, std::move(reference)).first;
                }
                auto reference = image->second;
                if (texture.sampler != nullptr) {
                    reference.mag_filter = texture.sampler->mag_filter;
                    reference.min_filter = texture.sampler->min_filter;
                    reference.wrap_s = texture.sampler->wrap_s;
                    reference.wrap_t = texture.sampler->wrap_t;
                }
                result.textures.push_back(std::move(reference));
            }

            result.materials.reserve(document->materials_count);
            for (cgltf_size index = 0; index < document->materials_count; ++index) {
                const auto& source = document->materials[index];
                ModelMaterial material;
                if (source.name != nullptr) {
                    material.name = source.name;
                }
                if (source.has_pbr_metallic_roughness) {
                    const auto& pbr = source.pbr_metallic_roughness;
                    material.base_color_factor = {
                        pbr.base_color_factor[0], pbr.base_color_factor[1],
                        pbr.base_color_factor[2], pbr.base_color_factor[3]};
                    material.opacity = pbr.base_color_factor[3];
                    material.metallic_factor = pbr.metallic_factor;
                    material.roughness_factor = pbr.roughness_factor;
                    if (!AssignTexture(
                            pbr.base_color_texture,
                            material.base_color_texture,
                            material.base_color_texcoord,
                            *document, "base-color", error) ||
                        !AssignTexture(
                            pbr.metallic_roughness_texture,
                            material.metallic_roughness_texture,
                            material.metallic_roughness_texcoord,
                            *document, "metallic-roughness", error)) {
                        return false;
                    }
                }
                material.emissive_factor = {
                    source.emissive_factor[0], source.emissive_factor[1],
                    source.emissive_factor[2]};
                material.normal_scale = source.normal_texture.scale;
                material.occlusion_strength = source.occlusion_texture.scale;
                material.double_sided = source.double_sided;
                if (!AssignTexture(
                        source.normal_texture, material.normal_texture,
                        material.normal_texcoord, *document, "normal", error) ||
                    !AssignTexture(
                        source.occlusion_texture, material.occlusion_texture,
                        material.occlusion_texcoord, *document, "occlusion", error) ||
                    !AssignTexture(
                        source.emissive_texture, material.emissive_texture,
                        material.emissive_texcoord, *document, "emissive", error)) {
                    return false;
                }
                switch (source.alpha_mode) {
                case cgltf_alpha_mode_opaque:
                    material.alpha_mode = ModelAlphaMode::Opaque;
                    break;
                case cgltf_alpha_mode_mask:
                    material.alpha_mode = ModelAlphaMode::Mask;
                    material.alpha_cutoff = source.alpha_cutoff;
                    break;
                case cgltf_alpha_mode_blend:
                    material.alpha_mode = ModelAlphaMode::Blend;
                    material.alpha_blended = true;
                    break;
                default:
                    error = "glTF material uses an unsupported alpha mode.";
                    return false;
                }
                if (!std::isfinite(material.base_color_factor.r) ||
                    !std::isfinite(material.base_color_factor.g) ||
                    !std::isfinite(material.base_color_factor.b) ||
                    !std::isfinite(material.base_color_factor.a) ||
                    !std::isfinite(material.metallic_factor) ||
                    !std::isfinite(material.roughness_factor) ||
                    !std::isfinite(material.normal_scale) ||
                    !std::isfinite(material.occlusion_strength) ||
                    !std::isfinite(material.alpha_cutoff)) {
                    error = "glTF material contains non-finite PBR values.";
                    return false;
                }
                result.materials.push_back(std::move(material));
            }

            std::vector<std::vector<std::uint32_t>> mesh_primitives(
                document->meshes_count);
            for (cgltf_size mesh_index = 0; mesh_index < document->meshes_count;
                 ++mesh_index) {
                const auto& mesh = document->meshes[mesh_index];
                auto& primitive_indices = mesh_primitives[mesh_index];
                primitive_indices.reserve(mesh.primitives_count);
                for (cgltf_size primitive_index = 0;
                     primitive_index < mesh.primitives_count; ++primitive_index) {
                    ModelPrimitive primitive;
                    if (!DecodePrimitive(
                            mesh.primitives[primitive_index],
                            asset_path,
                            mesh.name == nullptr ? std::string_view{} :
                                std::string_view{mesh.name},
                            mesh_index, primitive_index, *document,
                            material_indices, primitive, error)) {
                        return false;
                    }
                    primitive_indices.push_back(
                        static_cast<std::uint32_t>(result.primitives.size()));
                    result.primitives.push_back(std::move(primitive));
                }
            }

            result.nodes.resize(document->nodes_count);
            for (cgltf_size node_index = 0; node_index < document->nodes_count;
                 ++node_index) {
                const auto& source = document->nodes[node_index];
                auto& node = result.nodes[node_index];
                if (source.name != nullptr) {
                    node.name = source.name;
                }
                node.uses_matrix = source.has_matrix;
                cgltf_node_transform_local(&source, node.local_matrix.data());
                if (source.has_matrix) {
                    std::copy_n(source.matrix, 16, node.local_matrix.begin());
                }
                if (source.has_translation) {
                    std::copy_n(source.translation, 3, node.translation.begin());
                }
                if (source.has_rotation) {
                    std::copy_n(source.rotation, 4, node.rotation.begin());
                }
                if (source.has_scale) {
                    std::copy_n(source.scale, 3, node.scale.begin());
                }
                if (source.skin != nullptr) {
                    node.skin_index = PointerIndex(
                        source.skin, document->skins, document->skins_count);
                    if (node.skin_index == InvalidModelIndex) {
                        error = "glTF node references a skin outside the document.";
                        return false;
                    }
                }
                if (source.mesh != nullptr) {
                    node.mesh_index = PointerIndex(
                        source.mesh, document->meshes, document->meshes_count);
                    if (node.mesh_index == InvalidModelIndex) {
                        error = "glTF node references a mesh outside the document.";
                        return false;
                    }
                    node.primitives = mesh_primitives[node.mesh_index];
                    cgltf_size target_count = 0;
                    if (source.mesh->primitives_count != 0) {
                        target_count =
                            source.mesh->primitives[0].targets_count;
                        for (cgltf_size primitive_index = 1;
                             primitive_index < source.mesh->primitives_count;
                             ++primitive_index) {
                            if (source.mesh->primitives[primitive_index].targets_count !=
                                target_count) {
                                error =
                                    "glTF mesh primitives have inconsistent morph target counts.";
                                return false;
                            }
                        }
                    }
                    if ((source.weights_count != 0 &&
                         source.weights_count != target_count) ||
                        (source.mesh->weights_count != 0 &&
                         source.mesh->weights_count != target_count)) {
                        error = "glTF node morph weights do not match its mesh targets.";
                        return false;
                    }
                    const auto weight_count = source.weights_count != 0
                        ? source.weights_count : target_count;
                    node.morph_weights.assign(weight_count, 0.0f);
                    const float* weights = source.weights_count != 0
                        ? source.weights : source.mesh->weights;
                    if (weights != nullptr) {
                        for (cgltf_size weight_index = 0;
                             weight_index < weight_count; ++weight_index) {
                            if (!std::isfinite(weights[weight_index])) {
                                error = "glTF node has non-finite morph weights.";
                                return false;
                            }
                            node.morph_weights[weight_index] = weights[weight_index];
                        }
                    }
                }
                node.children.reserve(source.children_count);
                for (cgltf_size child_index = 0;
                     child_index < source.children_count; ++child_index) {
                    const auto child = PointerIndex(
                        source.children[child_index], document->nodes,
                        document->nodes_count);
                    if (child == InvalidModelIndex) {
                        error = "glTF node references a child outside the document.";
                        return false;
                    }
                    node.children.push_back(child);
                }
            }

            result.scenes.reserve(document->scenes_count);
            for (cgltf_size scene_index = 0; scene_index < document->scenes_count;
                 ++scene_index) {
                const auto& source = document->scenes[scene_index];
                ModelScene scene;
                if (source.name != nullptr) {
                    scene.name = source.name;
                }
                scene.root_nodes.reserve(source.nodes_count);
                for (cgltf_size node_index = 0; node_index < source.nodes_count;
                     ++node_index) {
                    const auto node = PointerIndex(
                        source.nodes[node_index], document->nodes,
                        document->nodes_count);
                    if (node == InvalidModelIndex) {
                        error = "glTF scene references a node outside the document.";
                        return false;
                    }
                    scene.root_nodes.push_back(node);
                }
                result.scenes.push_back(std::move(scene));
            }
            if (document->scene != nullptr) {
                for (cgltf_size scene_index = 0;
                     scene_index < document->scenes_count; ++scene_index) {
                    if (document->scene == &document->scenes[scene_index]) {
                        result.default_scene_index =
                            static_cast<std::uint32_t>(scene_index);
                        break;
                    }
                }
                if (result.default_scene_index == InvalidModelIndex) {
                    error = "glTF default scene is outside the document.";
                    return false;
                }
            }

            result.skins.reserve(document->skins_count);
            for (cgltf_size skin_index = 0; skin_index < document->skins_count;
                 ++skin_index) {
                const auto& source = document->skins[skin_index];
                ModelSkin skin;
                if (source.name != nullptr) {
                    skin.name = source.name;
                }
                if (source.skeleton != nullptr) {
                    skin.skeleton_node = PointerIndex(
                        source.skeleton, document->nodes, document->nodes_count);
                    if (skin.skeleton_node == InvalidModelIndex) {
                        error = "glTF skin skeleton node is outside the document.";
                        return false;
                    }
                }
                skin.joints.reserve(source.joints_count);
                for (cgltf_size joint_index = 0; joint_index < source.joints_count;
                     ++joint_index) {
                    const auto joint = PointerIndex(
                        source.joints[joint_index], document->nodes,
                        document->nodes_count);
                    if (joint == InvalidModelIndex) {
                        error = "glTF skin joint is outside the document.";
                        return false;
                    }
                    skin.joints.push_back(joint);
                }
                skin.inverse_bind_matrices.resize(source.joints_count);
                for (auto& matrix : skin.inverse_bind_matrices) {
                    matrix = {1.0f, 0.0f, 0.0f, 0.0f,
                              0.0f, 1.0f, 0.0f, 0.0f,
                              0.0f, 0.0f, 1.0f, 0.0f,
                              0.0f, 0.0f, 0.0f, 1.0f};
                }
                if (source.inverse_bind_matrices != nullptr) {
                    const auto* accessor = source.inverse_bind_matrices;
                    if (accessor->type != cgltf_type_mat4 ||
                        accessor->count != source.joints_count) {
                        error = "glTF inverse-bind accessor must contain one MAT4 per joint.";
                        return false;
                    }
                    std::vector<float> values;
                    if (!ReadAccessorFloats(
                            accessor, values, "inverse-bind matrices", error)) {
                        return false;
                    }
                    for (cgltf_size matrix_index = 0;
                         matrix_index < source.joints_count; ++matrix_index) {
                        std::copy_n(
                            values.begin() + matrix_index * 16, 16,
                            skin.inverse_bind_matrices[matrix_index].begin());
                    }
                }
                result.skins.push_back(std::move(skin));
            }

            result.animations.reserve(document->animations_count);
            for (cgltf_size animation_index = 0;
                 animation_index < document->animations_count; ++animation_index) {
                const auto& source = document->animations[animation_index];
                ModelAnimation animation;
                if (source.name != nullptr) {
                    animation.name = source.name;
                }
                animation.samplers.resize(source.samplers_count);
                std::vector<bool> sampler_components_assigned(
                    source.samplers_count, false);
                for (cgltf_size sampler_index = 0;
                     sampler_index < source.samplers_count; ++sampler_index) {
                    const auto& source_sampler = source.samplers[sampler_index];
                    auto& sampler = animation.samplers[sampler_index];
                    if (source_sampler.input == nullptr ||
                        source_sampler.output == nullptr ||
                        source_sampler.input->type != cgltf_type_scalar ||
                        source_sampler.input->component_type !=
                            cgltf_component_type_r_32f ||
                        source_sampler.output->component_type !=
                            cgltf_component_type_r_32f) {
                        error = "glTF animation sampler requires float input and output accessors.";
                        return false;
                    }
                    std::vector<float> times;
                    if (!ReadAccessorFloats(
                            source_sampler.input, times, "animation input", error) ||
                        !ReadAccessorFloats(
                            source_sampler.output, sampler.output_values,
                            "animation output", error)) {
                        return false;
                    }
                    if (times.empty()) {
                        error = "glTF animation sampler has no keyframes.";
                        return false;
                    }
                    for (std::size_t time_index = 1; time_index < times.size();
                         ++time_index) {
                        if (times[time_index] <= times[time_index - 1]) {
                            error = "glTF animation input times must be strictly increasing.";
                            return false;
                        }
                    }
                    sampler.input_times = std::move(times);
                    switch (source_sampler.interpolation) {
                    case cgltf_interpolation_type_linear:
                        sampler.interpolation = AnimationInterpolation::Linear;
                        break;
                    case cgltf_interpolation_type_step:
                        sampler.interpolation = AnimationInterpolation::Step;
                        break;
                    case cgltf_interpolation_type_cubic_spline:
                        sampler.interpolation = AnimationInterpolation::CubicSpline;
                        break;
                    default:
                        error = "glTF animation sampler uses an unsupported interpolation mode.";
                        return false;
                    }
                }
                animation.channels.reserve(source.channels_count);
                for (cgltf_size channel_index = 0;
                     channel_index < source.channels_count; ++channel_index) {
                    const auto& source_channel = source.channels[channel_index];
                    ModelAnimationChannel channel;
                    channel.sampler_index = PointerIndex(
                        source_channel.sampler, source.samplers,
                        source.samplers_count);
                    channel.node_index = PointerIndex(
                        source_channel.target_node, document->nodes,
                        document->nodes_count);
                    if (channel.sampler_index == InvalidModelIndex ||
                        channel.node_index == InvalidModelIndex) {
                        error = "glTF animation channel references an invalid sampler or node.";
                        return false;
                    }
                    std::size_t component_count = 0;
                    switch (source_channel.target_path) {
                    case cgltf_animation_path_type_translation:
                        channel.target_path = AnimationTargetPath::Translation;
                        component_count = 3;
                        break;
                    case cgltf_animation_path_type_rotation:
                        channel.target_path = AnimationTargetPath::Rotation;
                        component_count = 4;
                        break;
                    case cgltf_animation_path_type_scale:
                        channel.target_path = AnimationTargetPath::Scale;
                        component_count = 3;
                        break;
                    case cgltf_animation_path_type_weights: {
                        channel.target_path = AnimationTargetPath::Weights;
                        const auto& node = result.nodes[channel.node_index];
                        component_count = node.morph_weights.size();
                        if (component_count == 0) {
                            error = "glTF weight animation targets a node without morph targets.";
                            return false;
                        }
                        break;
                    }
                    default:
                        error = "glTF animation channel uses an unsupported target path.";
                        return false;
                    }
                    auto& sampler = animation.samplers[channel.sampler_index];
                    const auto& source_sampler =
                        source.samplers[channel.sampler_index];
                    const std::size_t interpolation_factor =
                        sampler.interpolation == AnimationInterpolation::CubicSpline
                            ? 3u : 1u;
                    const std::size_t output_components =
                        cgltf_num_components(source_sampler.output->type);
                    const std::size_t expected_count =
                        sampler.input_times.size() * component_count *
                        interpolation_factor;
                    if ((channel.target_path != AnimationTargetPath::Weights &&
                         output_components != component_count) ||
                        (channel.target_path == AnimationTargetPath::Weights &&
                         output_components != 1) ||
                        sampler.output_values.size() != expected_count) {
                        error = "glTF animation output does not match its target path and keyframe count.";
                        return false;
                    }
                    if (sampler_components_assigned[channel.sampler_index] &&
                        sampler.output_components != component_count) {
                        error = "A glTF animation sampler is reused with incompatible target dimensions.";
                        return false;
                    }
                    sampler.output_components =
                        static_cast<std::uint32_t>(component_count);
                    sampler_components_assigned[channel.sampler_index] = true;
                    animation.channels.push_back(channel);
                }
                result.animations.push_back(std::move(animation));
            }

            model = std::move(result);
            return true;
        }

    } // namespace

    bool ParseGltfModel(
        AssetManager& asset_manager, std::string_view asset_path,
        std::span<const std::byte> bytes, ModelAsset& model,
        std::string& error)
    {
        model = {};
        error.clear();
        if (bytes.empty() || bytes.size() > MaximumGltfAssetBytes) {
            error = "glTF asset is empty or exceeds the 256 MiB import limit.";
            return false;
        }
        try {
            if (!ParseDocument(asset_manager, asset_path, bytes, model, error)) {
                model = {};
                return false;
            }
        } catch (const std::exception& exception) {
            model = {};
            error = "Could not import glTF asset: " + std::string{exception.what()};
            return false;
        }
        return true;
    }

} // namespace Stratium::Assets::Detail
