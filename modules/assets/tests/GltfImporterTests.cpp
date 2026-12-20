#include "StratiumEngine/Assets/AnimationSampler.hpp"
#include "StratiumEngine/Assets/GltfImporter.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

    constexpr std::array<float, 9> TrianglePositions{
        0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f};

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void AppendU32(std::vector<std::byte>& bytes, std::uint32_t value)
    {
        for (std::size_t index = 0; index < 4; ++index) {
            bytes.push_back(static_cast<std::byte>(
                (value >> (index * 8)) & 0xFFu));
        }
    }

    struct FixtureBufferView {
        std::uint32_t offset = 0;
        std::uint32_t length = 0;
    };

    template <typename T, std::size_t Size>
    void AppendFixtureArray(
        std::vector<std::byte>& destination,
        const std::array<T, Size>& values,
        std::vector<FixtureBufferView>& views)
    {
        while (destination.size() % 4 != 0) {
            destination.push_back(std::byte{0});
        }
        FixtureBufferView view;
        view.offset = static_cast<std::uint32_t>(destination.size());
        const auto value_bytes = std::as_bytes(std::span{values});
        view.length = static_cast<std::uint32_t>(value_bytes.size());
        destination.insert(
            destination.end(), value_bytes.begin(), value_bytes.end());
        views.push_back(view);
    }

    std::string ComprehensiveGltfJson(
        std::size_t buffer_size,
        const std::vector<FixtureBufferView>& views)
    {
        std::ostringstream json;
        json << "{\"asset\":{\"version\":\"2.0\"},"
             << "\"buffers\":[{\"uri\":\"comprehensive.bin\","
             << "\"byteLength\":" << buffer_size << "}],"
             << "\"bufferViews\":[";
        for (std::size_t index = 0; index < views.size(); ++index) {
            if (index != 0) {
                json << ',';
            }
            json << "{\"buffer\":0,\"byteOffset\":" << views[index].offset
                 << ",\"byteLength\":" << views[index].length << '}';
        }
        json << "],\"accessors\":["
             << "{\"bufferView\":0,\"componentType\":5126,\"count\":3,"
                "\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0]},"
             << "{\"bufferView\":1,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
             << "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
             << "{\"bufferView\":3,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"},"
             << "{\"bufferView\":4,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"},"
             << "{\"bufferView\":5,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
             << "{\"bufferView\":6,\"componentType\":5121,\"count\":3,\"type\":\"VEC4\"},"
             << "{\"bufferView\":7,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
             << "{\"bufferView\":8,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
             << "{\"bufferView\":9,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
             << "{\"bufferView\":10,\"componentType\":5126,\"count\":1,\"type\":\"MAT4\"},"
             << "{\"bufferView\":11,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1]},"
             << "{\"bufferView\":12,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"},"
             << "{\"bufferView\":13,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"},"
             << "{\"bufferView\":14,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
             << "\"images\":[{\"uri\":\"albedo.png\"}],"
             << "\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,"
                "\"wrapS\":33071,\"wrapT\":33648}],"
             << "\"textures\":[{\"source\":0,\"sampler\":0}],"
             << "\"materials\":[{\"name\":\"CorePbr\","
                "\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.2,0.3,0.4,0.7],"
                "\"metallicFactor\":0.8,\"roughnessFactor\":0.4,"
                "\"baseColorTexture\":{\"index\":0,\"texCoord\":1},"
                "\"metallicRoughnessTexture\":{\"index\":0,\"texCoord\":0}},"
                "\"normalTexture\":{\"index\":0,\"texCoord\":0,\"scale\":0.75},"
                "\"occlusionTexture\":{\"index\":0,\"texCoord\":1,\"strength\":0.5},"
                "\"emissiveTexture\":{\"index\":0},"
                "\"emissiveFactor\":[0.1,0.2,0.3],\"alphaMode\":\"MASK\","
                "\"alphaCutoff\":0.25,\"doubleSided\":true}],"
             << "\"meshes\":[{\"name\":\"MorphMesh\",\"weights\":[0.25],"
                "\"extras\":{\"targetNames\":[\"Smile\"]},"
                "\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,"
                "\"TANGENT\":2,\"TEXCOORD_0\":3,\"TEXCOORD_1\":4,"
                "\"COLOR_0\":5,\"JOINTS_0\":6,\"WEIGHTS_0\":7},"
                "\"targets\":[{\"POSITION\":8,\"NORMAL\":9}],"
                "\"indices\":14,\"material\":0}]}],"
             << "\"nodes\":[{\"name\":\"MeshNode\",\"mesh\":0,\"skin\":0,"
                "\"children\":[1],\"weights\":[0.6],"
                "\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,2,3,4,1]},"
                "{\"name\":\"Joint\",\"translation\":[0,1,0]}],"
             << "\"skins\":[{\"name\":\"TestSkin\",\"skeleton\":1,"
                "\"joints\":[1],\"inverseBindMatrices\":10}],"
             << "\"scenes\":[{\"name\":\"MainScene\",\"nodes\":[0]}],"
             << "\"scene\":0,\"animations\":[{\"name\":\"MoveAndMorph\","
                "\"samplers\":[{\"input\":11,\"output\":12},"
                "{\"input\":11,\"output\":13,\"interpolation\":\"STEP\"}],"
                "\"channels\":[{\"sampler\":0,\"target\":{\"node\":1,"
                "\"path\":\"translation\"}},{\"sampler\":1,"
                "\"target\":{\"node\":0,\"path\":\"weights\"}}]}]}";
        return json.str();
    }

    std::vector<std::byte> BuildGlb(bool with_unsupported_extension)
    {
        std::string json =
            "{\"asset\":{\"version\":\"2.0\"},"
            "\"buffers\":[{\"byteLength\":36}],"
            "\"bufferViews\":[{\"buffer\":0,\"byteLength\":36}],"
            "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,"
            "\"count\":3,\"type\":\"VEC3\","
            "\"min\":[0,0,0],\"max\":[1,1,0]}],"
            "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],"
            "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}],"
            "\"scene\":0";
        if (with_unsupported_extension) {
            json += ",\"extensionsUsed\":[\"KHR_draco_mesh_compression\"]";
        }
        json += "}";
        while (json.size() % 4 != 0) {
            json.push_back(' ');
        }

        const auto binary_bytes = std::as_bytes(std::span{TrianglePositions});
        const std::uint32_t json_chunk_length =
            static_cast<std::uint32_t>(json.size());
        const std::uint32_t binary_chunk_length =
            static_cast<std::uint32_t>(binary_bytes.size());
        const std::uint32_t total_length = 12 + 8 + json_chunk_length +
            8 + binary_chunk_length;
        std::vector<std::byte> glb;
        glb.reserve(total_length);
        AppendU32(glb, 0x46546C67u);
        AppendU32(glb, 2);
        AppendU32(glb, total_length);
        AppendU32(glb, json_chunk_length);
        AppendU32(glb, 0x4E4F534Au);
        for (const char character : json) {
            glb.push_back(static_cast<std::byte>(character));
        }
        AppendU32(glb, binary_chunk_length);
        AppendU32(glb, 0x004E4942u);
        glb.insert(glb.end(), binary_bytes.begin(), binary_bytes.end());
        return glb;
    }

    class TemporaryAssets {
    public:
        TemporaryAssets()
        {
            m_root = std::filesystem::temp_directory_path() /
                ("StratiumGltfImporter-" + std::to_string(
                    std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(m_root / "models");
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
                std::cerr << "FAIL: temporary glTF assets should be removed\n";
                std::exit(EXIT_FAILURE);
            }
        }

        void Write(
            std::string_view relative_path,
            std::span<const std::byte> bytes)
        {
            const auto path = m_root / std::filesystem::path{relative_path};
            std::filesystem::create_directories(path.parent_path());
            std::ofstream file(path, std::ios::binary);
            Check(file.is_open(), "glTF fixture file should be created");
            file.write(
                reinterpret_cast<const char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
            Check(file.good(), "glTF fixture contents should be written");
        }

        void Write(std::string_view relative_path, std::string_view text)
        {
            Write(relative_path, std::as_bytes(std::span{text.data(), text.size()}));
        }

        Stratium::Assets::AssetManager& Manager()
        {
            return m_manager;
        }

    private:
        std::filesystem::path m_root;
        Stratium::Assets::AssetManager m_manager;
    };

    std::string TriangleJson(std::string_view buffer_uri)
    {
        return "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{"
               "\"uri\":\"" + std::string{buffer_uri} +
               "\",\"byteLength\":36}],\"bufferViews\":[{\"buffer\":0,"
               "\"byteLength\":36}],\"accessors\":[{\"bufferView\":0,"
               "\"componentType\":5126,\"count\":3,\"type\":\"VEC3\","
               "\"min\":[0,0,0],\"max\":[1,1,0]}],\"meshes\":[{"
               "\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],"
               "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}],"
               "\"scene\":0}";
    }

    void TestGltfJsonExternalBufferAndGlbImport()
    {
        TemporaryAssets assets;
        const auto position_bytes = std::as_bytes(std::span{TrianglePositions});
        assets.Write("models/triangle.bin", position_bytes);
        assets.Write("models/triangle.gltf", TriangleJson("triangle.bin"));

        Stratium::Assets::ModelAsset model;
        std::string error;
        Check(Stratium::Assets::ImportGltfModel(
                  assets.Manager(), "models/triangle.gltf", model, error),
            "valid glTF JSON with a project-relative buffer should import");
        Check(model.primitives.size() == 1 &&
                  model.primitives[0].vertices.size() == 3 &&
                  model.primitives[0].indices.size() == 3 &&
                  model.primitives[0].vertices[0].normal.z == 1.0f,
            "external-buffer glTF should produce indexed CPU mesh data");
        Check(model.scenes.size() == 1 && model.nodes.size() == 1,
            "glTF scene and node data should be represented in the CPU asset");

        const auto glb = BuildGlb(false);
        assets.Write("models/triangle.glb", glb);
        Check(Stratium::Assets::ImportGltfModel(
                  assets.Manager(), "models/triangle.glb", model, error),
            "valid GLB with an embedded buffer should import");
        Check(model.primitives.size() == 1 &&
                  model.primitives[0].vertices.size() == 3,
            "GLB should produce equivalent CPU mesh data");
    }

    void TestMalformedAccessorsAndExtensionsFailExplicitly()
    {
        TemporaryAssets assets;
        std::string malformed = TriangleJson("triangle.bin");
        const auto binary_bytes = std::as_bytes(std::span{TrianglePositions});
        assets.Write("models/triangle.bin", binary_bytes);
        const auto buffer_length = malformed.find("\"byteLength\":36");
        Check(buffer_length != std::string::npos,
            "glTF fixture should contain its declared buffer length");
        malformed.replace(buffer_length, 15, "\"byteLength\":8");
        assets.Write("models/malformed.gltf", malformed);

        Stratium::Assets::ModelAsset model;
        std::string error;
        Check(!Stratium::Assets::ImportGltfModel(
                  assets.Manager(), "models/malformed.gltf", model, error) &&
                  !error.empty() && model.primitives.empty(),
            "malformed buffer/accessor data should fail without partial output");

        const auto unsupported = BuildGlb(true);
        assets.Write("models/unsupported.glb", unsupported);
        Check(!Stratium::Assets::ImportGltfModel(
                  assets.Manager(), "models/unsupported.glb", model, error) &&
                  error.find("Unsupported glTF extension") != std::string::npos,
            "optional glTF extensions should be rejected with a named error");
    }

    void TestCoreScenePbrSkinMorphAndAnimationData()
    {
        TemporaryAssets assets;
        std::vector<std::byte> binary;
        std::vector<FixtureBufferView> views;
        AppendFixtureArray(binary, TrianglePositions, views);
        AppendFixtureArray(binary, std::array<float, 9>{
            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f}, views);
        AppendFixtureArray(binary, std::array<float, 12>{
            1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 0.0f, 1.0f}, views);
        AppendFixtureArray(binary, std::array<float, 6>{
            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f}, views);
        AppendFixtureArray(binary, std::array<float, 6>{
            0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f}, views);
        AppendFixtureArray(binary, std::array<float, 12>{
            1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.8f,
            0.0f, 0.0f, 1.0f, 0.6f}, views);
        AppendFixtureArray(binary, std::array<std::uint8_t, 12>{
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, views);
        AppendFixtureArray(binary, std::array<float, 12>{
            1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f, 0.0f}, views);
        AppendFixtureArray(binary, std::array<float, 9>{
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f}, views);
        AppendFixtureArray(binary, std::array<float, 9>{
            0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}, views);
        AppendFixtureArray(binary, std::array<float, 16>{
            1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}, views);
        AppendFixtureArray(binary, std::array<float, 2>{0.0f, 1.0f}, views);
        AppendFixtureArray(binary, std::array<float, 6>{
            0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}, views);
        AppendFixtureArray(binary, std::array<float, 2>{0.25f, 0.75f}, views);
        AppendFixtureArray(binary, std::array<std::uint16_t, 3>{0, 1, 2}, views);

        constexpr std::array<std::uint8_t, 68> PngBytes{
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,
            0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
            0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
            0x08, 0x04, 0x00, 0x00, 0x00, 0xB5, 0x1C, 0x0C,
            0x02, 0x00, 0x00, 0x00, 0x0B, 0x49, 0x44, 0x41,
            0x54, 0x78, 0xDA, 0x63, 0xFC, 0xFF, 0x1F, 0x00,
            0x03, 0x03, 0x02, 0x00, 0xEF, 0xBF, 0xAD, 0x2F,
            0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44,
            0xAE, 0x42, 0x60, 0x82};
        assets.Write("models/comprehensive.bin", binary);
        assets.Write("models/albedo.png", std::as_bytes(std::span{PngBytes}));
        const auto json = ComprehensiveGltfJson(binary.size(), views);
        assets.Write("models/comprehensive.gltf", json);

        Stratium::Assets::ModelAsset model;
        std::string error;
        Check(Stratium::Assets::ImportGltfModel(
                  assets.Manager(), "models/comprehensive.gltf", model, error),
            "glTF core scene, material, skin, morph and animation fixture should import");
        Check(model.primitives.size() == 1 && model.primitives[0].indices.size() == 3 &&
                  model.primitives[0].mode ==
                      Stratium::Assets::ModelPrimitiveMode::Triangles,
            "primitive geometry, indices, and topology should be retained");
        const auto& vertex = model.primitives[0].vertices[1];
        Check(vertex.position.x == 1.0f && vertex.normal.z == 1.0f &&
                  vertex.tangent.w == 1.0f && vertex.color0.g == 1.0f &&
                  vertex.texcoords[0].x == 1.0f &&
                  vertex.texcoords[1].y == 1.0f && vertex.joints[0] == 0 &&
                  vertex.weights[0] == 1.0f,
            "vertex attributes including UV sets and skin influences should import");
        Check(model.primitives[0].morph_targets.size() == 1 &&
                  model.primitives[0].morph_target_names[0] == "Smile" &&
                  model.primitives[0].morph_targets[0].position_deltas[1].z == 1.0f,
            "morph target names and position deltas should import");
        Check(model.materials.size() == 1 &&
                  model.materials[0].base_color_factor.a == 0.7f &&
                  model.materials[0].metallic_factor == 0.8f &&
                  model.materials[0].roughness_factor == 0.4f &&
                  model.materials[0].base_color_texture == 0 &&
                  model.materials[0].base_color_texcoord == 1 &&
                  model.materials[0].normal_scale == 0.75f &&
                  model.materials[0].occlusion_strength == 0.5f &&
                  model.materials[0].alpha_mode ==
                      Stratium::Assets::ModelAlphaMode::Mask &&
                  model.materials[0].alpha_cutoff == 0.25f &&
                  model.materials[0].double_sided,
            "core PBR material factors and texture metadata should import");
        Check(model.textures.size() == 1 &&
                  model.textures[0].mime_type == "image/png" &&
                  model.textures[0].encoded_bytes.size() == PngBytes.size() &&
                  model.textures[0].mag_filter == 9729 &&
                  model.textures[0].wrap_s == 33071 &&
                  model.textures[0].wrap_t == 33648,
            "external image bytes and glTF sampler settings should import");
        Check(model.default_scene_index == 0 && model.scenes.size() == 1 &&
                  model.scenes[0].root_nodes == std::vector<std::uint32_t>{0} &&
                  model.nodes.size() == 2 && model.nodes[0].children[0] == 1 &&
                  model.nodes[0].uses_matrix && model.nodes[0].local_matrix[12] == 2.0f &&
                  model.nodes[0].morph_weights == std::vector<float>{0.6f} &&
                  model.nodes[0].skin_index == 0,
            "default scene, node hierarchy, matrix transform and morph weights should import");
        Check(model.skins.size() == 1 && model.skins[0].joints ==
                  std::vector<std::uint32_t>{1} &&
                  model.skins[0].inverse_bind_matrices.size() == 1 &&
                  model.skins[0].inverse_bind_matrices[0][0] == 1.0f,
            "skin joint references and inverse-bind matrices should import");
        Check(model.animations.size() == 1 &&
                  model.animations[0].channels.size() == 2 &&
                  model.animations[0].samplers[0].input_times ==
                      std::vector<float>{0.0f, 1.0f} &&
                  model.animations[0].samplers[0].output_components == 3 &&
                  model.animations[0].samplers[1].interpolation ==
                      Stratium::Assets::AnimationInterpolation::Step &&
                  model.animations[0].samplers[1].output_components == 1 &&
                  model.animations[0].samplers[1].output_values ==
                      std::vector<float>{0.25f, 0.75f},
            "animation samplers, channels, interpolation and morph weights should import");

        Stratium::Assets::ModelPose pose;
        Check(Stratium::Assets::SampleModelAnimation(
                  model, 0, 0.5f, pose, error) &&
                  pose.node_morph_weights[0] == std::vector<float>{0.25f} &&
                  std::abs(pose.node_world_matrices[1][3].y - 3.5f) < 0.0001f,
            "imported animation should sample against the imported node hierarchy");
        std::vector<glm::mat4> joint_palette;
        Check(Stratium::Assets::BuildSkinPalette(
                  model, 0, 0, pose, joint_palette, error) &&
                  joint_palette.size() == 1 &&
                  std::abs(joint_palette[0][3].y - 0.5f) < 0.0001f,
            "imported inverse bind and animated joint should produce a palette");
        std::vector<Stratium::Assets::ModelVertex> deformed_vertices;
        Check(Stratium::Assets::DeformModelPrimitive(
                  model.primitives[0], pose.node_morph_weights[0],
                  joint_palette, deformed_vertices, error) &&
                  std::abs(deformed_vertices[1].position.y - 0.5f) < 0.0001f &&
                  std::abs(deformed_vertices[1].position.z - 0.25f) < 0.0001f,
            "imported animation should drive skinning and morph deformation");

        auto traversal_json = json;
        const auto image_uri = traversal_json.find("albedo.png");
        Check(image_uri != std::string::npos,
            "comprehensive glTF fixture should declare its image URI");
        traversal_json.replace(image_uri, std::string_view{"albedo.png"}.size(),
            "../../outside.png");
        assets.Write("models/traversal.gltf", traversal_json);
        Check(!Stratium::Assets::ImportGltfModel(
                  assets.Manager(), "models/traversal.gltf", model, error) &&
                  !error.empty() && model.primitives.empty(),
            "external image URI traversal should fail without partial model data");
    }

    void TestSparsePositionAccessor()
    {
        TemporaryAssets assets;
        std::vector<std::byte> binary;
        std::vector<FixtureBufferView> views;
        AppendFixtureArray(binary, std::array<std::uint8_t, 3>{0, 1, 2}, views);
        AppendFixtureArray(binary, TrianglePositions, views);
        std::ostringstream json;
        json << "{\"asset\":{\"version\":\"2.0\"},"
             << "\"buffers\":[{\"uri\":\"sparse.bin\",\"byteLength\":"
             << binary.size() << "}],\"bufferViews\":["
             << "{\"buffer\":0,\"byteOffset\":" << views[0].offset
             << ",\"byteLength\":" << views[0].length << "},"
             << "{\"buffer\":0,\"byteOffset\":" << views[1].offset
             << ",\"byteLength\":" << views[1].length << "}],"
             << "\"accessors\":[{\"componentType\":5126,\"count\":3,"
                "\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0],"
                "\"sparse\":{\"count\":3,\"indices\":{\"bufferView\":0,"
                "\"componentType\":5121},\"values\":{\"bufferView\":1}}}],"
             << "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],"
             << "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}],"
             << "\"scene\":0}";
        assets.Write("models/sparse.bin", binary);
        const auto sparse_json = json.str();
        assets.Write("models/sparse.gltf", sparse_json);

        Stratium::Assets::ModelAsset model;
        std::string error;
        Check(Stratium::Assets::ImportGltfModel(
                  assets.Manager(), "models/sparse.gltf", model, error),
            "valid sparse glTF accessors should import");
        Check(model.primitives.size() == 1 &&
                  model.primitives[0].vertices.size() == 3 &&
                  model.primitives[0].vertices[1].position.x == 1.0f &&
                  model.primitives[0].vertices[2].position.y == 1.0f,
            "sparse accessor values should be unpacked into typed vertices");
    }

} // namespace

int main()
{
    TestGltfJsonExternalBufferAndGlbImport();
    TestMalformedAccessorsAndExtensionsFailExplicitly();
    TestCoreScenePbrSkinMorphAndAnimationData();
    TestSparsePositionAccessor();
    std::cout << "glTF importer tests passed.\n";
    return EXIT_SUCCESS;
}