#include "ObjAssetParser.hpp"

#include <glm/geometric.hpp>

#include <cstddef>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

    using Stratium::Editor::Detail::ImportedObjMesh;
    using Stratium::Editor::Detail::ObjMaterialResolver;
    using Stratium::Editor::Detail::ObjMeshConsumer;
    using Stratium::Editor::Detail::ParseObjMeshes;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    std::vector<std::byte> ToBytes(std::string_view contents)
    {
        std::vector<std::byte> bytes;
        bytes.reserve(contents.size());
        for (const unsigned char character : contents) {
            bytes.push_back(static_cast<std::byte>(character));
        }
        return bytes;
    }

    bool Parse(
        std::string_view path, std::string_view contents,
        std::vector<ImportedObjMesh>& meshes, std::string& error,
        const ObjMaterialResolver& resolver = {})
    {
        meshes.clear();
        const auto bytes = ToBytes(contents);
        return ParseObjMeshes(
            path, bytes, resolver,
            [&meshes](ImportedObjMesh&& mesh, std::string&) {
                meshes.push_back(std::move(mesh));
                return true;
            },
            error);
    }

    void TestTriangulatesPolygonAndPreservesAttributes()
    {
        constexpr std::string_view Obj = R"(
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
vn 0 0 2
f 1/1/1 2/2/1 3/3/1 4/4/1
)";
        std::vector<ImportedObjMesh> meshes;
        std::string error;
        Check(Parse("models/quad.obj", Obj, meshes, error),
            "a valid OBJ polygon should import");
        Check(error.empty() && meshes.size() == 1,
            "successful OBJ import should produce one mesh without errors");
        Check(
            meshes[0].asset_id == "obj://models/quad.obj#0",
            "OBJ submeshes should have stable path-based IDs");
        Check(meshes[0].vertices.size() == 6,
            "a quad should be triangulated into six render vertices");
        Check(
            meshes[0].vertices[1].position == glm::vec3{1.0f, 0.0f, 0.0f} &&
                meshes[0].vertices[2].position == glm::vec3{1.0f, 1.0f, 0.0f} &&
                meshes[0].vertices[3].position == glm::vec3{0.0f, 0.0f, 0.0f} &&
                meshes[0].vertices[4].position == glm::vec3{1.0f, 1.0f, 0.0f},
            "polygon triangulation should use a deterministic triangle fan");
        Check(
            meshes[0].vertices[2].uv == glm::vec2{1.0f, 1.0f} &&
                glm::length(
                    meshes[0].vertices[0].normal -
                    glm::vec3{0.0f, 0.0f, 1.0f}) < 0.0001f &&
                meshes[0].vertices[0].lighting_enabled == 1.0f,
            "OBJ UVs and normalized normals should reach the renderer");
    }

    void TestSupportsNegativeIndicesAndGeneratedNormals()
    {
        constexpr std::string_view Obj = R"(
v 0 0 0
v 1 0 0
v 0 1 0
f -3 -2 -1
)";
        std::vector<ImportedObjMesh> meshes;
        std::string error;
        Check(Parse("triangle.obj", Obj, meshes, error),
            "negative OBJ indices should resolve against prior vertices");
        Check(
            meshes[0].vertices.size() == 3 &&
                meshes[0].vertices[0].uv == glm::vec2{0.0f} &&
                meshes[0].vertices[0].normal ==
                    glm::vec3{0.0f, 0.0f, 1.0f},
            "missing UVs and normals should use defaults and generated normals");
    }

    void TestLoadsBasicMtlDiffuseColorAndOpacity()
    {
        constexpr std::string_view Obj = R"(
mtllib materials/basic.mtl
v 0 0 0
v 1 0 0
v 0 1 0
usemtl painted
f 1 2 3
)";
        const ObjMaterialResolver resolver =
            [](std::string_view library_path,
               std::vector<std::byte>& bytes, std::string&) {
                if (library_path != "models/materials/basic.mtl") {
                    return false;
                }
                bytes = ToBytes(
                    "newmtl painted\nKd 0.25 0.5 0.75\nd 0.8\n");
                return true;
            };
        std::vector<ImportedObjMesh> meshes;
        std::string error;
        Check(Parse("models/painted.obj", Obj, meshes, error, resolver),
            "a basic relative MTL library should import");
        Check(
            meshes.size() == 1 &&
                meshes[0].material_name == "painted" &&
                meshes[0].alpha_blended,
            "OBJ usemtl should retain the selected basic MTL material");
        Check(
            glm::length(
                meshes[0].vertices[0].color -
                glm::vec3{0.25f, 0.5f, 0.75f}) < 0.0001f &&
                std::abs(meshes[0].vertices[0].alpha - 0.8f) < 0.0001f,
            "MTL Kd and d opacity should map to vertex material data");
    }

    void TestRejectsInvalidIndicesAndUnsupportedMtlTextures()
    {
        std::vector<ImportedObjMesh> meshes;
        std::string error;
        Check(
            !Parse(
                "triangle.obj",
                "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 4\n",
                meshes, error) &&
                error.find("invalid vertex/UV/normal index") !=
                    std::string::npos,
            "out-of-range OBJ face references should fail with a diagnostic");
        Check(meshes.empty(),
            "invalid OBJ input should not emit partially parsed meshes");

        const ObjMaterialResolver resolver =
            [](std::string_view, std::vector<std::byte>& bytes, std::string&) {
                bytes = ToBytes(
                    "newmtl painted\nmap_Kd diffuse.png\n");
                return true;
            };
        constexpr std::string_view TexturedObj =
            "mtllib basic.mtl\n"
            "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
            "usemtl painted\nf 1 2 3\n";
        Check(
            !Parse("triangle.obj", TexturedObj, meshes, error, resolver) &&
                error.find("texture maps are not supported") !=
                    std::string::npos,
            "unsupported MTL texture maps should fail explicitly");
    }

    void TestRejectsMaterialPathTraversal()
    {
        bool resolver_called = false;
        const ObjMaterialResolver resolver =
            [&resolver_called](
                std::string_view, std::vector<std::byte>&, std::string&) {
                resolver_called = true;
                return true;
            };
        std::vector<ImportedObjMesh> meshes;
        std::string error;
        Check(
            !Parse(
                "models/triangle.obj",
                "mtllib ../../outside.mtl\n",
                meshes, error, resolver),
            "MTL references that escape the project asset root should fail");
        Check(!resolver_called,
            "unsafe MTL paths must be rejected before dependency loading");
    }

} // namespace

int main()
{
    TestTriangulatesPolygonAndPreservesAttributes();
    TestSupportsNegativeIndicesAndGeneratedNormals();
    TestLoadsBasicMtlDiffuseColorAndOpacity();
    TestRejectsInvalidIndicesAndUnsupportedMtlTextures();
    TestRejectsMaterialPathTraversal();
    return EXIT_SUCCESS;
}
