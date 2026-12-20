#include "StratiumEngine/Assets/ObjImporter.hpp"

#include <glm/geometric.hpp>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    class TemporaryAssets {
    public:
        TemporaryAssets()
        {
            m_root = std::filesystem::temp_directory_path() /
                ("StratiumObjImporter-" + std::to_string(
                    std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(m_root / "models");
            std::filesystem::create_directories(m_root / "textures");
            Stratium::Assets::AssetManagerConfig config;
            config.root_directory = m_root;
            Check(m_manager.Initialize(config),
                "temporary AssetManager should initialize");
        }

        ~TemporaryAssets()
        {
            m_manager.Shutdown();
            std::error_code cleanup_error;
            std::filesystem::remove_all(m_root, cleanup_error);
            if (cleanup_error) {
                std::cerr << "FAIL: temporary OBJ assets should be removed\n";
                std::exit(EXIT_FAILURE);
            }
        }

        void Write(std::string_view relative_path, std::string_view contents)
        {
            const auto path = m_root / std::filesystem::path{relative_path};
            std::filesystem::create_directories(path.parent_path());
            std::ofstream file(path, std::ios::binary);
            Check(file.is_open(), "OBJ fixture file should be created");
            file.write(contents.data(),
                static_cast<std::streamsize>(contents.size()));
            Check(file.good(), "OBJ fixture contents should be written");
        }

        Stratium::Assets::AssetManager& Manager()
        {
            return m_manager;
        }

    private:
        std::filesystem::path m_root;
        Stratium::Assets::AssetManager m_manager;
    };

    void TestObjMtlGroupsNegativeIndicesAndTextures()
    {
        TemporaryAssets assets;
        assets.Write("models/scene.obj", R"obj(
mtllib scene.mtl
o House
g Front
usemtl Painted
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
f -4/1 -3/2 -2/3 -1/4
g Side
usemtl Plain
f 1 3 4
)obj");
        assets.Write("models/scene.mtl", R"mtl(
newmtl Painted
Ka 0.1 0.2 0.3
Kd 0.25 0.5 0.75
Ks 0.8 0.7 0.6
Ke 0.01 0.02 0.03
Ns 16
Ni 1.5
sharpness 5
illum 2
Tf 0.9
Tr 0.2
map_Kd ../textures/albedo.png
newmtl Plain
Kd 1 1 1
)mtl");
        assets.Write("textures/albedo.png", "fixture bytes; importer stores URI only");

        Stratium::Assets::ModelAsset model;
        std::string error;
        Check(Stratium::Assets::ImportObjAsset(
                  assets.Manager(), "models/scene.obj", model, error),
            "valid OBJ/MTL with negative indices should import");
        Check(error.empty() && model.primitives.size() == 2,
            "each object/group/material partition should become a primitive");
        Check(model.primitives[0].name == "House/Front" &&
                  model.primitives[1].name == "House/Side",
            "object and group names should be preserved");
        Check(model.primitives[0].vertices.size() == 6 &&
                  model.primitives[0].indices.size() == 6 &&
                  model.primitives[1].vertices.size() == 3,
            "polygon faces should be triangulated into CPU vertices and indices");
        Check(model.primitives[0].material_index == 0 &&
                  model.primitives[1].material_index == 1 &&
                  model.materials.size() == 2,
            "usemtl partitions should reference deterministic typed materials");
        Check(glm::length(
                  model.primitives[0].vertices[0].normal -
                  glm::vec3{0.0f, 0.0f, 1.0f}) < 0.0001f,
            "missing normals should be generated from face winding");
        Check(glm::length(
                  glm::vec3{model.materials[0].base_color_factor} -
                  glm::vec3{0.25f, 0.5f, 0.75f}) < 0.0001f &&
                  std::abs(model.materials[0].opacity - 0.8f) < 0.0001f &&
                  model.materials[0].alpha_blended,
            "MTL diffuse color and transparency should populate material data");
        Check(model.materials[0].base_color_texture == 0 &&
                  model.textures.size() == 1 &&
                  model.textures[0].uri == "textures/albedo.png",
            "map_Kd should resolve to a safe AssetManager-relative reference");
        Check(model.nodes.size() == 2 && model.scenes.size() == 1 &&
                  model.scenes[0].root_nodes.size() == 2,
            "OBJ primitives should be represented by a CPU scene and nodes");
    }

    void TestMalformedObjAndUnsupportedMtlFailExplicitly()
    {
        TemporaryAssets assets;
        assets.Write("models/bad-index.obj",
            "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 4\n");

        Stratium::Assets::ModelAsset model;
        std::string error;
        Check(!Stratium::Assets::ImportObjAsset(
                  assets.Manager(), "models/bad-index.obj", model, error) &&
                  error.find("invalid vertex/UV/normal index") !=
                      std::string::npos &&
                  model.primitives.empty(),
            "out-of-range face references should fail without partial output");

        assets.Write("models/unsafe.obj",
            "mtllib unsafe.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
        assets.Write("models/unsafe.mtl",
            "newmtl Painted\nmap_Kd ../../outside.png\n");
        Check(!Stratium::Assets::ImportObjAsset(
                  assets.Manager(), "models/unsafe.obj", model, error) &&
                  error.find("relative image path") != std::string::npos,
            "texture references escaping the asset root should fail explicitly");

        assets.Write("models/unsupported.obj",
            "mtllib unsupported.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\n"
            "usemtl Painted\nf 1 2 3\n");
        assets.Write("models/unsupported.mtl",
            "newmtl Painted\nmap_Bump normal.png\n");
        Check(!Stratium::Assets::ImportObjAsset(
                  assets.Manager(), "models/unsupported.obj", model, error) &&
                  error.find("texture map is not supported") !=
                      std::string::npos,
            "unsupported MTL texture maps should not be silently ignored");
    }

} // namespace

int main()
{
    TestObjMtlGroupsNegativeIndicesAndTextures();
    TestMalformedObjAndUnsupportedMtlFailExplicitly();
    std::cout << "OBJ importer tests passed.\n";
    return EXIT_SUCCESS;
}