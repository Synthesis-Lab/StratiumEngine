#include "ObjAssetParser.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Stratium::Editor::Detail {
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

        struct ObjMaterial {
            glm::vec3 diffuse_color{1.0f};
            float opacity = 1.0f;
        };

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
                } else if (directive == "Kd") {
                    float red = 0.0f;
                    float green = 0.0f;
                    float blue = 0.0f;
                    if (current_material == nullptr || values.size() != 3 ||
                        !ParseFloat(values[0], red) ||
                        !ParseFloat(values[1], green) ||
                        !ParseFloat(values[2], blue) ||
                        red < 0.0f || red > 1.0f ||
                        green < 0.0f || green > 1.0f ||
                        blue < 0.0f || blue > 1.0f) {
                        error = "Invalid MTL diffuse color in '" +
                                std::string{library_path} + "' at line " +
                                std::to_string(line_number) + ".";
                        return false;
                    }
                    current_material->diffuse_color = {red, green, blue};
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
                } else if (directive.starts_with("map_") ||
                           directive == "bump" || directive == "disp" ||
                           directive == "decal" || directive == "norm") {
                    error = "MTL texture maps are not supported yet ('" +
                            std::string{directive} + "' in '" +
                            std::string{library_path} + "').";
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
        std::size_t expanded_vertex_count = 0;
        std::size_t line_number = 0;

        const auto fail_line = [&error, &line_number](std::string message) {
            error = std::move(message) + " (line " +
                    std::to_string(line_number) + ").";
            return false;
        };
        const auto get_mesh = [&]() -> MeshBuilder& {
            const auto found = mesh_indices.find(current_material);
            if (found != mesh_indices.end()) {
                return meshes[found->second];
            }
            MeshBuilder builder;
            builder.mesh.material_name = current_material;
            builder.mesh.asset_id =
                std::string{ObjAssetPrefix} + normalized_path + "#" +
                std::to_string(meshes.size());
            if (!current_material.empty()) {
                const auto material = materials.find(current_material);
                builder.diffuse_color = material->second.diffuse_color;
                builder.opacity = material->second.opacity;
                builder.mesh.alpha_blended = material->second.opacity < 1.0f;
            }
            const auto index = meshes.size();
            meshes.push_back(std::move(builder));
            mesh_indices.emplace(current_material, index);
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
            } else if (directive == "mtllib" || directive == "o" ||
                       directive == "g" || directive == "s") {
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

} // namespace Stratium::Editor::Detail
