#include "StratiumEngine/Assets/ObjImporter.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Stratium::Assets {
    namespace {

        constexpr std::size_t MaximumObjBytes = 128u * 1024u * 1024u;
        constexpr std::size_t MaximumMaterialLibraryBytes =
            16u * 1024u * 1024u;
        constexpr std::size_t MaximumObjLineBytes = 1024u * 1024u;
        constexpr std::size_t MaximumObjElements = 5u * 1024u * 1024u;
        constexpr std::size_t MaximumExpandedVertices =
            5u * 1024u * 1024u;
        constexpr std::size_t MaximumMaterialCount = 100000;
        constexpr std::string_view ObjAssetPrefix = "obj://";

        struct ImportedObjMesh {
            std::string asset_id;
            std::string name;
            std::string material_name;
            std::string diffuse_texture_uri;
            glm::vec3 diffuse_color{1.0f};
            float opacity = 1.0f;
            ModelMaterial material;
            std::vector<ModelVertex> vertices;
            bool alpha_blended = false;
        };

        using ObjMaterialResolver = std::function<bool(
            std::string_view, std::vector<std::byte>&, std::string&)>;
        using ObjMeshConsumer = std::function<bool(
            ImportedObjMesh&&, std::string&)>;

        struct ObjMaterial {
            glm::vec3 ambient_color{0.0f};
            glm::vec3 diffuse_color{1.0f};
            glm::vec3 specular_color{0.0f};
            glm::vec3 emissive_color{0.0f};
            glm::vec3 transmission_filter{1.0f};
            float opacity = 1.0f;
            float shininess = 0.0f;
            float index_of_refraction = 1.0f;
            float sharpness = 0.0f;
            int illumination_model = 0;
            std::string diffuse_texture_uri;
        };

        bool ResolveTexturePath(
            const std::filesystem::path& material_path,
            std::string_view texture_name, std::string& output);

        struct ObjCorner {
            std::size_t position = 0;
            std::size_t texcoord = 0;
            std::size_t normal = 0;
            bool has_texcoord = false;
            bool has_normal = false;
        };

        struct MeshBuilder {
            ImportedObjMesh mesh;
            glm::vec3 diffuse_color{1.0f};
            float opacity = 1.0f;
            std::string diffuse_texture_uri;
        };

        std::string_view Trim(std::string_view text)
        {
            while (!text.empty() &&
                   (text.front() == ' ' || text.front() == '\t' ||
                    text.front() == '\r')) {
                text.remove_prefix(1);
            }
            while (!text.empty() &&
                   (text.back() == ' ' || text.back() == '\t' ||
                    text.back() == '\r')) {
                text.remove_suffix(1);
            }
            return text;
        }

        std::pair<std::string_view, std::string_view> SplitDirective(
            std::string_view line)
        {
            const auto separator = line.find_first_of(" \t");
            if (separator == std::string_view::npos) {
                return {line, {}};
            }
            return {line.substr(0, separator), Trim(line.substr(separator + 1))};
        }

        std::vector<std::string_view> SplitWords(std::string_view text)
        {
            std::vector<std::string_view> words;
            while (!(text = Trim(text)).empty()) {
                const auto separator = text.find_first_of(" \t");
                if (separator == std::string_view::npos) {
                    words.push_back(text);
                    break;
                }
                words.push_back(text.substr(0, separator));
                text.remove_prefix(separator + 1);
            }
            return words;
        }

        bool ParseFloat(std::string_view text, float& value)
        {
            if (text.empty()) {
                return false;
            }
            const auto parsed = std::from_chars(
                text.data(), text.data() + text.size(), value,
                std::chars_format::general);
            return parsed.ec == std::errc{} &&
                   parsed.ptr == text.data() + text.size() &&
                   std::isfinite(value);
        }

        bool ParseInteger(std::string_view text, std::int64_t& value)
        {
            if (text.empty()) {
                return false;
            }
            const auto parsed =
                std::from_chars(text.data(), text.data() + text.size(), value);
            return parsed.ec == std::errc{} &&
                   parsed.ptr == text.data() + text.size();
        }

        bool ParseMaterialLibrary(
            std::string_view library_path,
            std::span<const std::byte> bytes,
            std::unordered_map<std::string, ObjMaterial>& materials,
            std::string& error)
        {
            if (bytes.empty() || bytes.size() > MaximumMaterialLibraryBytes) {
                error = "MTL library is empty or exceeds the 16 MiB limit: " +
                        std::string{library_path};
                return false;
            }
            const std::string_view contents{
                reinterpret_cast<const char*>(bytes.data()), bytes.size()};
            if (contents.find('\0') != std::string_view::npos) {
                error = "MTL library contains binary data: " +
                        std::string{library_path};
                return false;
            }

            ObjMaterial* current_material = nullptr;
            std::size_t line_number = 0;
            std::size_t line_start = 0;
            while (line_start <= contents.size()) {
                const auto line_end = contents.find('\n', line_start);
                auto line = contents.substr(
                    line_start,
                    line_end == std::string_view::npos
                        ? contents.size() - line_start
                        : line_end - line_start);
                if (line.size() > MaximumObjLineBytes) {
                    error = "MTL line exceeds the 1 MiB limit: " +
                            std::string{library_path};
                    return false;
                }
                line_start = line_end == std::string_view::npos
                    ? contents.size() + 1
                    : line_end + 1;
                ++line_number;

                if (const auto comment = line.find('#');
                    comment != std::string_view::npos) {
                    line = line.substr(0, comment);
                }
                line = Trim(line);
                if (line.empty()) {
                    continue;
                }
                const auto [directive, values_text] = SplitDirective(line);
                const auto values = SplitWords(values_text);
                if (directive == "newmtl") {
                    const auto name = Trim(values_text);
                    if (name.empty() ||
                        materials.size() >= MaximumMaterialCount ||
                        !materials.emplace(std::string{name}, ObjMaterial{})
                             .second) {
                        error = "Invalid or duplicate material in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    current_material = &materials.at(std::string{name});
                } else if (directive == "Ka" || directive == "Kd" ||
                           directive == "Ks" || directive == "Ke") {
                    glm::vec3 color;
                    if (current_material == nullptr || values.size() != 3 ||
                        !ParseFloat(values[0], color.x) ||
                        !ParseFloat(values[1], color.y) ||
                        !ParseFloat(values[2], color.z) ||
                        color.x < 0.0f || color.x > 1.0f ||
                        color.y < 0.0f || color.y > 1.0f ||
                        color.z < 0.0f || color.z > 1.0f) {
                        error = "Invalid MTL color in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    if (directive == "Ka") {
                        current_material->ambient_color = color;
                    } else if (directive == "Kd") {
                        current_material->diffuse_color = color;
                    } else if (directive == "Ks") {
                        current_material->specular_color = color;
                    } else {
                        current_material->emissive_color = color;
                    }
                } else if (directive == "d" || directive == "Tr") {
                    float opacity = 0.0f;
                    if (current_material == nullptr || values.size() != 1 ||
                        !ParseFloat(values.front(), opacity) ||
                        opacity < 0.0f || opacity > 1.0f) {
                        error = "Invalid MTL opacity in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    current_material->opacity =
                        directive == "Tr" ? 1.0f - opacity : opacity;
                } else if (directive == "Ns" || directive == "Ni" ||
                           directive == "sharpness") {
                    float value = 0.0f;
                    const float maximum = directive == "Ni" ? 10.0f : 1000.0f;
                    if (current_material == nullptr || values.size() != 1 ||
                        !ParseFloat(values.front(), value) || value < 0.0f ||
                        value > maximum) {
                        error = "Invalid MTL scalar in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    if (directive == "Ns") {
                        current_material->shininess = value;
                    } else if (directive == "Ni") {
                        current_material->index_of_refraction = value;
                    } else {
                        current_material->sharpness = value;
                    }
                } else if (directive == "illum") {
                    std::int64_t illumination_model = 0;
                    if (current_material == nullptr || values.size() != 1 ||
                        !ParseInteger(values.front(), illumination_model) ||
                        illumination_model < 0 || illumination_model > 10) {
                        error = "Invalid MTL illumination model in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    current_material->illumination_model =
                        static_cast<int>(illumination_model);
                } else if (directive == "Tf") {
                    glm::vec3 filter{1.0f};
                    if (current_material == nullptr ||
                        (values.size() != 1 && values.size() != 3) ||
                        !ParseFloat(values[0], filter.x) ||
                        (values.size() == 3 &&
                         (!ParseFloat(values[1], filter.y) ||
                          !ParseFloat(values[2], filter.z))) ||
                        filter.x < 0.0f || filter.x > 1.0f ||
                        filter.y < 0.0f || filter.y > 1.0f ||
                        filter.z < 0.0f || filter.z > 1.0f) {
                        error = "Invalid MTL transmission filter in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    if (values.size() == 1) {
                        filter.y = filter.x;
                        filter.z = filter.x;
                    }
                    current_material->transmission_filter = filter;
                } else if (directive == "map_Kd") {
                    std::string texture_path;
                    if (current_material == nullptr ||
                        !ResolveTexturePath(
                            std::filesystem::path{std::string{library_path}},
                            values_text, texture_path)) {
                        error = "MTL diffuse texture must be a supported, "
                                "relative image path without map options in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    current_material->diffuse_texture_uri =
                        std::move(texture_path);
                } else if (directive.starts_with("map_") ||
                           directive == "bump" || directive == "disp" ||
                           directive == "decal" || directive == "norm") {
                    error = "MTL texture map is not supported ('" +
                            std::string{directive} + "' in '" +
                            std::string{library_path} + "').";
                    return false;
                } else {
                    error = "Unsupported MTL directive '" +
                            std::string{directive} + "' in '" +
                            std::string{library_path} + "' at line " +
                            std::to_string(line_number) + ".";
                    return false;
                }
            }
            return true;
        }

        bool NormalizeObjPath(std::string_view asset_path, std::string& output)
        {
            if (asset_path.empty() ||
                asset_path.find('\0') != std::string_view::npos ||
                asset_path.find('\\') != std::string_view::npos) {
                return false;
            }
            const std::filesystem::path path{std::string{asset_path}};
            if (path.is_absolute() || path.has_root_name()) {
                return false;
            }
            for (const auto& component : path) {
                if (component == "." || component == "..") {
                    return false;
                }
            }
            auto extension = path.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (extension != ".obj") {
                return false;
            }
            output = path.lexically_normal().generic_string();
            return !output.empty();
        }

        bool ResolveMaterialPath(
            const std::filesystem::path& obj_path,
            std::string_view library_name, std::string& output)
        {
            if (library_name.empty() ||
                library_name.find('\\') != std::string_view::npos ||
                library_name.find(':') != std::string_view::npos) {
                return false;
            }
            const std::filesystem::path relative{
                std::string{library_name}};
            if (relative.is_absolute() || relative.has_root_name()) {
                return false;
            }
            const auto resolved =
                (obj_path.parent_path() / relative).lexically_normal();
            if (resolved.empty() || resolved.is_absolute() ||
                resolved.has_root_name() || *resolved.begin() == "..") {
                return false;
            }
            auto extension = resolved.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (extension != ".mtl") {
                return false;
            }
            output = resolved.generic_string();
            return true;
        }

        bool ResolveTexturePath(
            const std::filesystem::path& material_path,
            std::string_view texture_name, std::string& output)
        {
            if (texture_name.empty() ||
                texture_name.find('\0') != std::string_view::npos ||
                texture_name.find('\\') != std::string_view::npos ||
                texture_name.find(':') != std::string_view::npos ||
                texture_name.starts_with('-')) {
                return false;
            }
            const std::filesystem::path relative{std::string{texture_name}};
            if (relative.is_absolute() || relative.has_root_name()) {
                return false;
            }
            const auto resolved =
                (material_path.parent_path() / relative).lexically_normal();
            if (resolved.empty() || resolved.is_absolute() ||
                resolved.has_root_name() || *resolved.begin() == "..") {
                return false;
            }
            auto extension = resolved.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (extension != ".png" && extension != ".jpg" &&
                extension != ".jpeg" && extension != ".ktx2") {
                return false;
            }
            output = resolved.generic_string();
            return !output.empty();
        }

        bool ResolveIndex(
            std::string_view text, std::size_t count, std::size_t& index)
        {
            std::int64_t source_index = 0;
            if (!ParseInteger(text, source_index) || source_index == 0) {
                return false;
            }
            if (source_index > 0) {
                const auto one_based =
                    static_cast<std::uint64_t>(source_index);
                if (one_based > count) {
                    return false;
                }
                index = static_cast<std::size_t>(one_based - 1);
                return true;
            }
            if (count > static_cast<std::size_t>(
                            std::numeric_limits<std::int64_t>::max()) ||
                source_index < -static_cast<std::int64_t>(count)) {
                return false;
            }
            index = static_cast<std::size_t>(
                static_cast<std::int64_t>(count) + source_index);
            return true;
        }

        bool ParseCorner(
            std::string_view token, std::size_t position_count,
            std::size_t texcoord_count, std::size_t normal_count,
            ObjCorner& corner)
        {
            const auto first_slash = token.find('/');
            const auto position_text = token.substr(0, first_slash);
            if (!ResolveIndex(position_text, position_count, corner.position)) {
                return false;
            }
            if (first_slash == std::string_view::npos) {
                return true;
            }

            const auto second_slash = token.find('/', first_slash + 1);
            const auto texcoord_text = token.substr(
                first_slash + 1,
                second_slash == std::string_view::npos
                    ? token.size() - first_slash - 1
                    : second_slash - first_slash - 1);
            if (!texcoord_text.empty()) {
                if (!ResolveIndex(
                        texcoord_text, texcoord_count, corner.texcoord)) {
                    return false;
                }
                corner.has_texcoord = true;
            }
            if (second_slash != std::string_view::npos) {
                if (token.find('/', second_slash + 1) !=
                    std::string_view::npos) {
                    return false;
                }
                const auto normal_text = token.substr(second_slash + 1);
                if (!normal_text.empty()) {
                    if (!ResolveIndex(
                            normal_text, normal_count, corner.normal)) {
                        return false;
                    }
                    corner.has_normal = true;
                }
            }
            return true;
        }

        bool ParseObjMaterialLibraries(
            std::string_view contents, const std::filesystem::path& obj_path,
            const ObjMaterialResolver& resolver,
            std::unordered_map<std::string, ObjMaterial>& materials,
            std::string& error)
        {
            std::vector<std::string> library_paths;
            std::size_t line_start = 0;
            while (line_start <= contents.size()) {
                const auto line_end = contents.find('\n', line_start);
                auto line = contents.substr(
                    line_start,
                    line_end == std::string_view::npos
                        ? contents.size() - line_start
                        : line_end - line_start);
                if (line.size() > MaximumObjLineBytes) {
                    error = "OBJ line exceeds the 1 MiB limit.";
                    return false;
                }
                line_start = line_end == std::string_view::npos
                    ? contents.size() + 1
                    : line_end + 1;
                if (const auto comment = line.find('#');
                    comment != std::string_view::npos) {
                    line = line.substr(0, comment);
                }
                line = Trim(line);
                if (line.empty()) {
                    continue;
                }
                const auto [directive, values_text] = SplitDirective(line);
                if (directive != "mtllib") {
                    continue;
                }
                const auto names = SplitWords(values_text);
                if (names.empty()) {
                    error = "OBJ mtllib directive has no library path.";
                    return false;
                }
                for (const auto name : names) {
                    std::string normalized_path;
                    if (!ResolveMaterialPath(
                            obj_path, name, normalized_path)) {
                        error =
                            "OBJ material library must be a relative .mtl file "
                            "inside the project assets directory.";
                        return false;
                    }
                    if (std::find(
                            library_paths.begin(), library_paths.end(),
                            normalized_path) == library_paths.end()) {
                        library_paths.push_back(std::move(normalized_path));
                    }
                }
            }
            if (library_paths.empty()) {
                return true;
            }
            if (!resolver) {
                error = "OBJ references an MTL library but no resolver is configured.";
                return false;
            }
            for (const auto& library_path : library_paths) {
                std::vector<std::byte> library_bytes;
                if (!resolver(library_path, library_bytes, error)) {
                    if (error.empty()) {
                        error = "Could not load OBJ material library: " +
                                library_path;
                    }
                    return false;
                }
                if (!ParseMaterialLibrary(
                        library_path, library_bytes, materials, error)) {
                    return false;
                }
            }
            return true;
        }

    } // namespace

    bool ParseObjMeshes(
        std::string_view asset_path, std::span<const std::byte> bytes,
        const ObjMaterialResolver& resolve_material,
        const ObjMeshConsumer& consume_mesh, std::string& error)
    {
        error.clear();
        std::string normalized_path;
        if (!NormalizeObjPath(asset_path, normalized_path) ||
            bytes.empty() || bytes.size() > MaximumObjBytes) {
            error =
                "OBJ path is invalid or the file is empty/exceeds the 128 MiB limit.";
            return false;
        }
        if (!consume_mesh) {
            error = "OBJ mesh consumer is not configured.";
            return false;
        }
        const std::string_view contents{
            reinterpret_cast<const char*>(bytes.data()), bytes.size()};
        if (contents.find('\0') != std::string_view::npos) {
            error = "OBJ file contains binary data.";
            return false;
        }
        const std::filesystem::path obj_path{normalized_path};
        std::unordered_map<std::string, ObjMaterial> materials;
        if (!ParseObjMaterialLibraries(
                contents, obj_path, resolve_material, materials, error)) {
            return false;
        }

        std::vector<glm::vec3> positions;
        std::vector<glm::vec2> texcoords;
        std::vector<glm::vec3> normals;
        std::vector<MeshBuilder> meshes;
        std::unordered_map<std::string, std::size_t> mesh_indices;
        std::string current_material;
        std::string current_object_name;
        std::string current_group_name;
        std::size_t expanded_vertex_count = 0;
        std::size_t line_number = 0;

        const auto fail_line = [&error, &line_number](std::string message) {
            error = std::move(message) + " (line " +
                    std::to_string(line_number) + ").";
            return false;
        };
        const auto get_mesh = [&]() -> MeshBuilder& {
            std::string mesh_key = current_object_name;
            mesh_key.push_back('\x1F');
            mesh_key += current_group_name;
            mesh_key.push_back('\x1F');
            mesh_key += current_material;
            const auto found = mesh_indices.find(mesh_key);
            if (found != mesh_indices.end()) {
                return meshes[found->second];
            }
            MeshBuilder builder;
            builder.mesh.material_name = current_material;
            builder.mesh.name = current_object_name;
            if (!current_group_name.empty()) {
                if (!builder.mesh.name.empty()) {
                    builder.mesh.name += "/";
                }
                builder.mesh.name += current_group_name;
            }
            builder.mesh.asset_id =
                std::string{ObjAssetPrefix} + normalized_path + "#" +
                std::to_string(meshes.size());
            if (!current_material.empty()) {
                const auto material = materials.find(current_material);
                builder.diffuse_color = material->second.diffuse_color;
                builder.opacity = material->second.opacity;
                builder.diffuse_texture_uri =
                    material->second.diffuse_texture_uri;
                builder.mesh.alpha_blended = material->second.opacity < 1.0f;
                builder.mesh.material.name = current_material;
                builder.mesh.material.base_color_factor = glm::vec4{
                    material->second.diffuse_color, material->second.opacity};
                builder.mesh.material.ambient_factor =
                    material->second.ambient_color;
                builder.mesh.material.specular_factor =
                    material->second.specular_color;
                builder.mesh.material.emissive_factor =
                    material->second.emissive_color;
                builder.mesh.material.transmission_filter =
                    material->second.transmission_filter;
                builder.mesh.material.opacity = material->second.opacity;
                builder.mesh.material.shininess =
                    material->second.shininess;
                builder.mesh.material.index_of_refraction =
                    material->second.index_of_refraction;
                builder.mesh.material.sharpness =
                    material->second.sharpness;
                builder.mesh.material.illumination_model =
                    material->second.illumination_model;
                builder.mesh.material.alpha_blended =
                    material->second.opacity < 1.0f;
                if (builder.mesh.name.empty()) {
                    builder.mesh.name = current_material;
                }
            }
            builder.mesh.diffuse_color = builder.diffuse_color;
            builder.mesh.opacity = builder.opacity;
            builder.mesh.diffuse_texture_uri = builder.diffuse_texture_uri;
            const auto index = meshes.size();
            meshes.push_back(std::move(builder));
            mesh_indices.emplace(std::move(mesh_key), index);
            return meshes.back();
        };

        std::size_t line_start = 0;
        while (line_start <= contents.size()) {
            const auto line_end = contents.find('\n', line_start);
            auto line = contents.substr(
                line_start,
                line_end == std::string_view::npos
                    ? contents.size() - line_start
                    : line_end - line_start);
            line_start = line_end == std::string_view::npos
                ? contents.size() + 1
                : line_end + 1;
            ++line_number;
            if (line.size() > MaximumObjLineBytes) {
                return fail_line("OBJ line exceeds the 1 MiB limit");
            }

            if (const auto comment = line.find('#');
                comment != std::string_view::npos) {
                line = line.substr(0, comment);
            }
            line = Trim(line);
            if (line.empty()) {
                continue;
            }
            const auto [directive, values_text] = SplitDirective(line);
            const auto values = SplitWords(values_text);
            if (directive == "v") {
                float x = 0.0f;
                float y = 0.0f;
                float z = 0.0f;
                float w = 1.0f;
                if ((values.size() != 3 && values.size() != 4) ||
                    !ParseFloat(values[0], x) ||
                    !ParseFloat(values[1], y) ||
                    !ParseFloat(values[2], z) ||
                    (values.size() == 4 && !ParseFloat(values[3], w)) ||
                    w == 0.0f) {
                    return fail_line("Invalid OBJ vertex position");
                }
                if (positions.size() >= MaximumObjElements) {
                    return fail_line("OBJ exceeds the vertex count limit");
                }
                positions.emplace_back(x / w, y / w, z / w);
                if (!std::isfinite(positions.back().x) ||
                    !std::isfinite(positions.back().y) ||
                    !std::isfinite(positions.back().z)) {
                    return fail_line("OBJ vertex position is out of range");
                }
            } else if (directive == "vt") {
                float u = 0.0f;
                float v = 0.0f;
                float w = 0.0f;
                if ((values.size() != 2 && values.size() != 3) ||
                    !ParseFloat(values[0], u) ||
                    !ParseFloat(values[1], v) ||
                    (values.size() == 3 && !ParseFloat(values[2], w))) {
                    return fail_line("Invalid OBJ texture coordinate");
                }
                if (texcoords.size() >= MaximumObjElements) {
                    return fail_line("OBJ exceeds the texture-coordinate limit");
                }
                texcoords.emplace_back(u, v);
            } else if (directive == "vn") {
                float x = 0.0f;
                float y = 0.0f;
                float z = 0.0f;
                if (values.size() != 3 ||
                    !ParseFloat(values[0], x) ||
                    !ParseFloat(values[1], y) ||
                    !ParseFloat(values[2], z)) {
                    return fail_line("Invalid OBJ vertex normal");
                }
                const glm::vec3 normal{x, y, z};
                const float length_squared = glm::dot(normal, normal);
                if (normals.size() >= MaximumObjElements ||
                    !std::isfinite(length_squared) ||
                    length_squared < 1.0e-12f) {
                    return fail_line("OBJ normal is invalid or exceeds the limit");
                }
                normals.push_back(normal / std::sqrt(length_squared));
            } else if (directive == "usemtl") {
                current_material = std::string{Trim(values_text)};
                if (current_material.empty()) {
                    return fail_line("OBJ usemtl directive has no material name");
                }
                if (!materials.contains(current_material)) {
                    return fail_line(
                        "OBJ references an undefined MTL material '" +
                        current_material + "'");
                }
            } else if (directive == "f") {
                if (values.size() < 3) {
                    return fail_line("OBJ face must contain at least three corners");
                }
                std::vector<ObjCorner> corners;
                corners.reserve(values.size());
                for (const auto value : values) {
                    ObjCorner corner;
                    if (!ParseCorner(
                            value, positions.size(), texcoords.size(),
                            normals.size(), corner)) {
                        return fail_line(
                            "OBJ face contains an invalid vertex/UV/normal index");
                    }
                    corners.push_back(corner);
                }
                auto& mesh = get_mesh();
                for (std::size_t fan_index = 1;
                     fan_index + 1 < corners.size(); ++fan_index) {
                    if (expanded_vertex_count >
                        MaximumExpandedVertices - 3) {
                        return fail_line(
                            "OBJ exceeds the expanded triangle vertex limit");
                    }
                    const auto& first = corners[0];
                    const auto& second = corners[fan_index];
                    const auto& third = corners[fan_index + 1];
                    const auto& first_position = positions[first.position];
                    const auto& second_position = positions[second.position];
                    const auto& third_position = positions[third.position];
                    const glm::vec3 face_normal = glm::cross(
                        second_position - first_position,
                        third_position - first_position);
                    const float face_normal_length_squared =
                        glm::dot(face_normal, face_normal);
                    const glm::vec3 generated_normal =
                        std::isfinite(face_normal_length_squared) &&
                                face_normal_length_squared > 1.0e-12f
                            ? face_normal /
                                  std::sqrt(face_normal_length_squared)
                            : glm::vec3{0.0f, 0.0f, 1.0f};

                    for (const auto* corner : {&first, &second, &third}) {
                        const glm::vec3 normal = corner->has_normal
                            ? normals[corner->normal]
                            : generated_normal;
                        const glm::vec2 uv = corner->has_texcoord
                            ? texcoords[corner->texcoord]
                            : glm::vec2{0.0f};
                        mesh.mesh.vertices.push_back({
                            positions[corner->position],
                            mesh.diffuse_color,
                            uv,
                            mesh.opacity,
                            0.0f,
                            normal,
                            0.0f,
                            1.0f,
                            1.0f});
                    }
                    expanded_vertex_count += 3;
                }
            } else if (directive == "o") {
                current_object_name = std::string{Trim(values_text)};
            } else if (directive == "g") {
                current_group_name = std::string{Trim(values_text)};
            } else if (directive == "mtllib" || directive == "s") {
                continue;
            } else {
                return fail_line(
                    "Unsupported OBJ directive '" +
                    std::string{directive} + "'");
            }
        }

        if (expanded_vertex_count == 0 || meshes.empty()) {
            error = "OBJ asset contains no renderable triangle faces.";
            return false;
        }
        for (auto& builder : meshes) {
            if (builder.mesh.vertices.empty()) {
                continue;
            }
            std::string consume_error;
            if (!consume_mesh(
                    std::move(builder.mesh), consume_error)) {
                error = consume_error.empty()
                    ? "OBJ mesh consumer rejected an imported mesh."
                    : std::move(consume_error);
                return false;
            }
        }
        error.clear();
        return true;
    }

    bool ImportObjAsset(
        AssetManager& asset_manager, std::string_view relative_path,
        ModelAsset& model, std::string& error)
    {
        model = {};
        error.clear();

        const auto obj_handle = asset_manager.Load(relative_path);
        if (!obj_handle) {
            error = "Could not load OBJ asset: " + asset_manager.GetLastError();
            return false;
        }
        const auto* obj_data = asset_manager.Get(obj_handle);
        if (!obj_data) {
            error = "Loaded OBJ asset could not be accessed.";
            if (!asset_manager.Unload(obj_handle)) {
                error += " Asset cleanup failed: " + asset_manager.GetLastError();
            }
            return false;
        }
        const std::string normalized_path = obj_data->path;
        const auto obj_bytes_view = obj_data->GetBytes();
        const std::vector<std::byte> obj_bytes{
            obj_bytes_view.begin(), obj_bytes_view.end()};

        const ObjMaterialResolver resolve_material =
            [&asset_manager](
                std::string_view material_path,
                std::vector<std::byte>& bytes, std::string& resolver_error) {
                const auto material_handle = asset_manager.Load(material_path);
                if (!material_handle) {
                    resolver_error = "Could not load OBJ material library '" +
                        std::string{material_path} + "': " +
                        asset_manager.GetLastError();
                    return false;
                }
                const auto* material_data = asset_manager.Get(material_handle);
                if (!material_data) {
                    resolver_error =
                        "Loaded OBJ material library could not be accessed.";
                    if (!asset_manager.Unload(material_handle)) {
                        resolver_error += " Asset cleanup failed: " +
                            asset_manager.GetLastError();
                    }
                    return false;
                }
                const auto material_bytes = material_data->GetBytes();
                bytes.assign(material_bytes.begin(), material_bytes.end());
                if (!asset_manager.Unload(material_handle)) {
                    resolver_error =
                        "Could not release OBJ material library: " +
                        asset_manager.GetLastError();
                    return false;
                }
                return true;
            };

        std::vector<ImportedObjMesh> imported_meshes;
        const ObjMeshConsumer consume_mesh =
            [&imported_meshes](
                ImportedObjMesh&& imported, std::string&) {
                imported_meshes.push_back(std::move(imported));
                return true;
            };
        const bool imported = ParseObjMeshes(
            normalized_path, obj_bytes, resolve_material,
            consume_mesh, error);
        if (!asset_manager.Unload(obj_handle)) {
            if (error.empty()) {
                error = "Could not release imported OBJ data: " +
                    asset_manager.GetLastError();
            } else {
                error += " Asset cleanup failed: " +
                    asset_manager.GetLastError();
            }
            model = {};
            return false;
        }
        if (!imported) {
            model = {};
            return false;
        }

        std::unordered_map<std::string, std::uint32_t> material_indices;
        for (auto& imported_mesh : imported_meshes) {
            ModelPrimitive primitive;
            primitive.name = std::move(imported_mesh.name);
            primitive.asset_id = std::move(imported_mesh.asset_id);
            primitive.material_name = imported_mesh.material_name;
            primitive.vertices = std::move(imported_mesh.vertices);
            primitive.alpha_blended = imported_mesh.alpha_blended;
            if (!imported_mesh.material_name.empty()) {
                auto material_index = material_indices.find(
                    imported_mesh.material_name);
                if (material_index == material_indices.end()) {
                    auto material = std::move(imported_mesh.material);
                    if (!imported_mesh.diffuse_texture_uri.empty()) {
                        auto texture = std::find_if(
                            model.textures.begin(), model.textures.end(),
                            [&imported_mesh](const TextureReference& reference) {
                                return reference.uri ==
                                    imported_mesh.diffuse_texture_uri;
                            });
                        if (texture == model.textures.end()) {
                            model.textures.push_back({
                                imported_mesh.diffuse_texture_uri, {}});
                            material.base_color_texture =
                                static_cast<std::uint32_t>(
                                    model.textures.size() - 1);
                        } else {
                            material.base_color_texture =
                                static_cast<std::uint32_t>(
                                    std::distance(model.textures.begin(), texture));
                        }
                    }
                    const auto next_index = static_cast<std::uint32_t>(
                        model.materials.size());
                    model.materials.push_back(std::move(material));
                    material_indices.emplace(
                        imported_mesh.material_name, next_index);
                    primitive.material_index = next_index;
                } else {
                    primitive.material_index = material_index->second;
                }
            }
            primitive.indices.reserve(primitive.vertices.size());
            for (std::size_t vertex = 0;
                 vertex < primitive.vertices.size(); ++vertex) {
                primitive.indices.push_back(
                    static_cast<std::uint32_t>(vertex));
            }
            const auto primitive_index = static_cast<std::uint32_t>(
                model.primitives.size());
            model.primitives.push_back(std::move(primitive));

            ModelNode node;
            node.name = model.primitives.back().name;
            node.primitives.push_back(primitive_index);
            model.nodes.push_back(std::move(node));
        }

        if (!model.nodes.empty()) {
            ModelScene scene;
            scene.name = std::filesystem::path{normalized_path}
                             .filename().string();
            scene.root_nodes.reserve(model.nodes.size());
            for (std::size_t index = 0; index < model.nodes.size(); ++index) {
                scene.root_nodes.push_back(static_cast<std::uint32_t>(index));
            }
            model.scenes.push_back(std::move(scene));
        }
        for (const auto& texture : model.textures) {
            const auto texture_handle = asset_manager.Load(texture.uri);
            if (!texture_handle) {
                error = "OBJ material texture '" + texture.uri +
                    "' could not be resolved: " + asset_manager.GetLastError();
                model = {};
                return false;
            }
            if (!asset_manager.Unload(texture_handle)) {
                error = "OBJ material texture could not be released: " +
                    asset_manager.GetLastError();
                model = {};
                return false;
            }
        }
        return true;
    }

} // namespace Stratium::Assets
