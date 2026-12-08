#include "GltfAssetParser.hpp"

#include <glm/geometric.hpp>

#include <bit>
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
                "{\"baseColorFactor\":[0.25,0.5,0.75,1]}}],";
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
    TestRejectsMalformedAndUnsupportedAssets();
    TestRejectsGlbWithoutSupportedTriangleMeshes();
    std::cout << "Editor GLB parser tests passed.\n";
    return EXIT_SUCCESS;
}
