#include "GltfAssetParser.hpp"

#include <glm/geometric.hpp>

#include <bit>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void AppendUint32(std::vector<std::byte>& bytes, std::uint32_t value)
    {
        for (std::size_t shift = 0; shift < 32; shift += 8) {
            bytes.push_back(static_cast<std::byte>((value >> shift) & 0xFFu));
        }
    }

    std::string MakeGlbJson(
        std::string_view version, int primitive_mode,
        std::string_view buffer_uri, bool include_material)
    {
        std::string json =
            "{\"asset\":{\"version\":\"" + std::string{version} +
            "\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
            "\"nodes\":[{\"mesh\":0,\"translation\":[1,2,3]}],"
            "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},"
            "\"mode\":" + std::to_string(primitive_mode);
        if (include_material) {
            json +=
                ",\"material\":0}]}],\"materials\":[{\"pbrMetallicRoughness\":"
                "{\"baseColorFactor\":[0.25,0.5,0.75,1],"
                "\"metallicFactor\":0.35,\"roughnessFactor\":0.65}}],";
        } else {
            json += "}]}],";
        }
        json += "\"buffers\":[{\"byteLength\":36";
        if (!buffer_uri.empty()) {
            json += ",\"uri\":\"" + std::string{buffer_uri} + "\"";
        }
        json +=
            "}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,"
            "\"byteLength\":36}],\"accessors\":[{\"bufferView\":0,"
            "\"byteOffset\":0,\"componentType\":5126,\"count\":3,"
            "\"type\":\"VEC3\"}]}";
        return json;
    }

    std::vector<std::byte> BuildTriangleGlb(
        std::string_view version = "2.0", int primitive_mode = 4,
        std::string_view buffer_uri = {}, bool include_material = true)
    {
        auto json = MakeGlbJson(
            version, primitive_mode, buffer_uri, include_material);
        while (json.size() % 4 != 0) {
            json.push_back(' ');
        }
        std::vector<std::byte> binary;
        constexpr float positions[] = {
            0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f};
        for (const float position : positions) {
            AppendUint32(binary, std::bit_cast<std::uint32_t>(position));
        }

        const auto total_size = 12 + 8 + json.size() + 8 + binary.size();
        std::vector<std::byte> glb;
        glb.reserve(total_size);
        AppendUint32(glb, 0x46546C67u);
        AppendUint32(glb, 2);
        AppendUint32(glb, static_cast<std::uint32_t>(total_size));
        AppendUint32(glb, static_cast<std::uint32_t>(json.size()));
        AppendUint32(glb, 0x4E4F534Au);
        for (const char character : json) {
            glb.push_back(static_cast<std::byte>(character));
        }
        AppendUint32(glb, static_cast<std::uint32_t>(binary.size()));
        AppendUint32(glb, 0x004E4942u);
        glb.insert(glb.end(), binary.begin(), binary.end());
        return glb;
    }

    std::vector<std::byte> BuildTexturedTriangleGlb(
        std::string_view alpha_mode = "MASK",
        std::string_view image_mime_type = "image/png",
        bool include_texcoords = true,
        bool include_metallic_roughness_texture = false,
        bool include_normal_texture = false)
    {
        std::string json =
            "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
            "\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
            "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0";
        if (include_texcoords) {
            json += ",\"TEXCOORD_0\":1";
        }
        json += "},\"material\":0}]}],\"materials\":[{\"alphaMode\":\"" +
                std::string{alpha_mode} + "\",\"alphaCutoff\":0.4,";
        if (include_normal_texture) {
            json += "\"normalTexture\":{\"index\":0},";
        }
        json +=
            "\"pbrMetallicRoughness\":{"
            "\"baseColorFactor\":[0.25,0.5,0.75,0.8],"
            "\"metallicFactor\":0.35,\"roughnessFactor\":0.65,";
        if (include_metallic_roughness_texture) {
            json += "\"metallicRoughnessTexture\":{\"index\":0},";
        }
        json +=
            "\"baseColorTexture\":{\"index\":0}}}],"
            "\"textures\":[{\"source\":0}],"
            "\"images\":[{\"bufferView\":2,\"mimeType\":\"" +
            std::string{image_mime_type} + "\"}],"
            "\"buffers\":[{\"byteLength\":128}],"
            "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,"
            "\"byteLength\":36},{\"buffer\":0,\"byteOffset\":36,"
            "\"byteLength\":24},{\"buffer\":0,\"byteOffset\":60,"
            "\"byteLength\":68}],"
            "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,"
            "\"count\":3,\"type\":\"VEC3\"},{\"bufferView\":1,"
            "\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"}]}";
        while (json.size() % 4 != 0) {
            json.push_back(' ');
        }

        std::vector<std::byte> binary;
        constexpr float vertex_data[] = {
            0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f,
            1.0f, 0.0f,
            0.0f, 1.0f};
        for (const float value : vertex_data) {
            AppendUint32(binary, std::bit_cast<std::uint32_t>(value));
        }
        constexpr std::array<std::byte, 68> embedded_png{
            std::byte{0x89}, std::byte{0x50}, std::byte{0x4E}, std::byte{0x47},
            std::byte{0x0D}, std::byte{0x0A}, std::byte{0x1A}, std::byte{0x0A},
            std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x0D},
            std::byte{0x49}, std::byte{0x48}, std::byte{0x44}, std::byte{0x52},
            std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x01},
            std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x01},
            std::byte{0x08}, std::byte{0x04}, std::byte{0x00}, std::byte{0x00},
            std::byte{0x00}, std::byte{0xB5}, std::byte{0x1C}, std::byte{0x0C},
            std::byte{0x02}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
            std::byte{0x0B}, std::byte{0x49}, std::byte{0x44}, std::byte{0x41},
            std::byte{0x54}, std::byte{0x78}, std::byte{0xDA}, std::byte{0x63},
            std::byte{0xFC}, std::byte{0xFF}, std::byte{0x1F}, std::byte{0x00},
            std::byte{0x03}, std::byte{0x03}, std::byte{0x02}, std::byte{0x00},
            std::byte{0xEF}, std::byte{0xA3}, std::byte{0x7F}, std::byte{0x9B},
            std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
            std::byte{0x49}, std::byte{0x45}, std::byte{0x4E}, std::byte{0x44},
            std::byte{0xAE}, std::byte{0x42}, std::byte{0x60}, std::byte{0x82}};
        binary.insert(binary.end(), embedded_png.begin(), embedded_png.end());

        const auto total_size = 12 + 8 + json.size() + 8 + binary.size();
        std::vector<std::byte> glb;
        glb.reserve(total_size);
        AppendUint32(glb, 0x46546C67u);
        AppendUint32(glb, 2);
        AppendUint32(glb, static_cast<std::uint32_t>(total_size));
        AppendUint32(glb, static_cast<std::uint32_t>(json.size()));
        AppendUint32(glb, 0x4E4F534Au);
        for (const char character : json) {
            glb.push_back(static_cast<std::byte>(character));
        }
        AppendUint32(glb, static_cast<std::uint32_t>(binary.size()));
        AppendUint32(glb, 0x004E4942u);
        glb.insert(glb.end(), binary.begin(), binary.end());
        return glb;
    }

    bool Parse(
        const std::vector<std::byte>& bytes,
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh>& meshes,
        std::string& error)
    {
        meshes.clear();
        return Stratium::Editor::Detail::ParseGltfMeshes(
            "models/triangle.glb", bytes,
            [&meshes](
                Stratium::Editor::Detail::ImportedGltfMesh&& mesh,
                std::string&) {
                meshes.push_back(std::move(mesh));
                return true;
            },
            error);
    }

    void TestParsesTriangleAndTransformsNode()
    {
        const auto bytes = BuildTriangleGlb();
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh> meshes;
        std::string error;
        Check(Parse(bytes, meshes, error), "valid GLB should import");
        Check(error.empty(), "successful import should not report an error");
        Check(meshes.size() == 1, "one node primitive should produce one mesh");
        Check(
            meshes[0].asset_id == "gltf://models/triangle.glb#0/0",
            "imported mesh should have a stable path-based asset ID");
        Check(meshes[0].vertices.size() == 3,
            "triangle should expand to three render vertices");
        Check(
            meshes[0].vertices[1].position == glm::vec3{2.0f, 2.0f, 3.0f},
            "node translation should be applied to imported vertices");
        Check(
            glm::length(
                meshes[0].vertices[0].color - glm::vec3{0.25f, 0.5f, 0.75f}) <
                0.0001f,
            "base-color factor should be retained on imported vertices");
        Check(
            glm::length(meshes[0].vertices[0].normal -
                        glm::vec3{0.0f, 0.0f, 1.0f}) < 0.0001f &&
                meshes[0].vertices[0].lighting_enabled == 1.0f,
            "missing glTF normals should be generated and enable lighting");
        Check(
            std::abs(meshes[0].vertices[0].metallic - 0.35f) < 0.0001f &&
                std::abs(meshes[0].vertices[0].roughness - 0.65f) < 0.0001f,
            "metallic and roughness factors should be retained");
    }

    void TestParsesEmbeddedBaseColorTextureAndAlphaMask()
    {
        const auto bytes = BuildTexturedTriangleGlb();
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh> meshes;
        std::string error;
        Check(Parse(bytes, meshes, error),
            "embedded PNG base-color texture should import");
        Check(meshes.size() == 1, "textured triangle should produce one mesh");
        Check(
            meshes[0].base_color_texture != nullptr,
            "base-color texture should be retained for GPU upload");
        Check(
            meshes[0].base_color_texture->asset_id ==
                "gltf://models/triangle.glb#texture/0",
            "embedded image should receive a stable texture asset ID");
        Check(
            meshes[0].base_color_texture->png_bytes.size() == 68,
            "embedded PNG bytes should be retained");
        Check(
            meshes[0].vertices[1].uv == glm::vec2{1.0f, 0.0f} &&
                meshes[0].vertices[2].uv == glm::vec2{0.0f, 1.0f},
            "TEXCOORD_0 should be copied to expanded vertices");
        Check(
            std::abs(meshes[0].vertices[0].alpha - 0.8f) < 0.0001f &&
                std::abs(meshes[0].vertices[0].alpha_cutoff - 0.4f) <
                    0.0001f,
            "MASK material alpha and cutoff should be retained");
        Check(
            !meshes[0].alpha_blended,
            "MASK material should not use alpha blending");
    }

    void TestParsesBlendMaterials()
    {
        const auto bytes = BuildTexturedTriangleGlb("BLEND");
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh> meshes;
        std::string error;
        Check(Parse(bytes, meshes, error),
            "BLEND materials should parse when their geometry is supported");
        Check(meshes.size() == 1,
            "transparent primitive should produce one mesh");
        Check(
            meshes[0].alpha_blended &&
                std::abs(meshes[0].vertices[0].alpha - 0.8f) < 0.0001f &&
                meshes[0].vertices[0].alpha_cutoff == 0.0f,
            "BLEND material should preserve base alpha without a mask cutoff");
    }

    void TestRejectsUnsupportedPbrTextures()
    {
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh> meshes;
        std::string error;
        Check(
            !Parse(BuildTexturedTriangleGlb(
                      "OPAQUE", "image/png", true, true),
                  meshes, error) &&
                error.find("metallic-roughness textures") !=
                    std::string::npos,
            "unsupported metallic-roughness textures should be rejected clearly");
        Check(
            !Parse(BuildTexturedTriangleGlb(
                      "OPAQUE", "image/png", true, false, true),
                  meshes, error) &&
                error.find("normal textures") != std::string::npos,
            "unsupported normal textures should be rejected clearly");
    }

    void TestRejectsUnsupportedTextureFormatsAndMissingUv()
    {
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh> meshes;
        std::string error;
        Check(
            !Parse(BuildTexturedTriangleGlb("MASK", "image/jpeg"), meshes, error),
            "JPEG base-color textures should be rejected until decoding exists");
        Check(
            error.find("embedded PNG") != std::string::npos,
            "unsupported texture format should explain the supported image type");

        Check(
            !Parse(BuildTexturedTriangleGlb("MASK", "image/png", false),
                meshes, error),
            "a textured mesh without TEXCOORD_0 should be rejected");
        Check(
            error.find("TEXCOORD_0") != std::string::npos,
            "missing texture coordinates should have a clear diagnostic");
    }

    void TestRejectsMalformedAndUnsupportedAssets()
    {
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh> meshes(1);
        std::string error;
        const std::vector<std::byte> invalid_header(12);
        Check(!Parse(invalid_header, meshes, error),
            "invalid GLB header should be rejected");
        Check(meshes.empty(), "failed parse should not expose partial meshes");
        Check(!error.empty(), "invalid GLB should provide a diagnostic");

        auto truncated_glb = BuildTriangleGlb();
        truncated_glb.resize(18);
        Check(!Parse(truncated_glb, meshes, error),
            "truncated GLB chunks should be rejected");
        Check(!error.empty(), "truncated GLB should provide a diagnostic");

        const auto wrong_version = BuildTriangleGlb("1.0");
        Check(!Parse(wrong_version, meshes, error),
            "unsupported glTF version should be rejected");
        Check(!error.empty(),
            "unsupported version should provide a diagnostic");

        const auto external_buffer =
            BuildTriangleGlb("2.0", 4, "external.bin");
        Check(!Parse(external_buffer, meshes, error),
            "external URI buffers should be rejected");
        Check(
            error.find("embedded geometry") != std::string::npos,
            "external-buffer failure should explain the requirement");
    }

    void TestRejectsGlbWithoutSupportedTriangleMeshes()
    {
        const auto point_primitive = BuildTriangleGlb("2.0", 0);
        std::vector<Stratium::Editor::Detail::ImportedGltfMesh> meshes;
        std::string error;
        Check(!Parse(point_primitive, meshes, error),
            "point primitives should not be treated as triangle meshes");
        Check(
            error.find("no supported static triangle meshes") !=
                std::string::npos,
            "unsupported-only model should report an actionable error");
        Check(meshes.empty(), "unsupported-only model should return no meshes");
    }

} // namespace

int main()
{
    TestParsesTriangleAndTransformsNode();
    TestParsesEmbeddedBaseColorTextureAndAlphaMask();
    TestParsesBlendMaterials();
    TestRejectsUnsupportedPbrTextures();
    TestRejectsUnsupportedTextureFormatsAndMissingUv();
    TestRejectsMalformedAndUnsupportedAssets();
    TestRejectsGlbWithoutSupportedTriangleMeshes();
    std::cout << "Editor GLB parser tests passed.\n";
    return EXIT_SUCCESS;
}
