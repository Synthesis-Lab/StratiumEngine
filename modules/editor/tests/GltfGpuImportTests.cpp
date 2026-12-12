#include "StratiumEngine/Core/Engine.hpp"
#include "StratiumEngine/Core/SceneSerializer.hpp"
#include "StratiumEngine/Editor/Editor.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"
#include "ImageTestFixtures.hpp"

#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifndef STRATIUM_TEST_PROJECT_ROOT
#error "STRATIUM_TEST_PROJECT_ROOT must be defined"
#endif

namespace Stratium::Editor::Detail {

    struct EditorIntegrationTestAccess {
        static bool LoadGltfAsset(Editor& editor, std::string_view path)
        {
            return editor.LoadGltfAsset(path);
        }

        static void CreateEntitiesFromGltfAsset(
            Editor& editor, std::string_view path,
            const glm::vec3& placement_position = glm::vec3{0.0f})
        {
            editor.CreateEntitiesFromGltfAsset(path, placement_position);
        }

        static void ResolveGltfMeshes(Editor& editor)
        {
            editor.ResolveGltfMeshes();
        }

        static bool LoadObjAsset(Editor& editor, std::string_view path)
        {
            return editor.LoadObjAsset(path);
        }

        static void CreateEntitiesFromObjAsset(
            Editor& editor, std::string_view path,
            const glm::vec3& placement_position = glm::vec3{0.0f})
        {
            editor.CreateEntitiesFromObjAsset(path, placement_position);
        }

        static void ResolveObjMeshes(Editor& editor)
        {
            editor.ResolveObjMeshes();
        }

        static Graphics::TextureHandle LoadSpriteTexture(
            Editor& editor, std::string_view path)
        {
            return editor.LoadSpriteTexture(path);
        }

        static std::size_t ObjMeshCount(const Editor& editor)
        {
            return editor.m_obj_meshes.size();
        }

        static bool IsObjAlphaBlended(
            const Editor& editor, std::string_view mesh_asset_id)
        {
            const auto found = editor.m_obj_mesh_alpha_blending.find(
                std::string{mesh_asset_id});
            return found != editor.m_obj_mesh_alpha_blending.end() &&
                   found->second;
        }

        static Graphics::MeshHandle GetObjMesh(
            const Editor& editor, std::string_view mesh_asset_id)
        {
            const auto found =
                editor.m_obj_meshes.find(std::string{mesh_asset_id});
            return found == editor.m_obj_meshes.end()
                ? Graphics::MeshHandle{}
                : found->second;
        }

        static void ConfigureProject(Editor& editor, const std::filesystem::path& root)
        {
            editor.m_project_root = root;
            editor.m_asset_root = root / "assets";
            editor.m_asset_directory = editor.m_asset_root;
            const std::string scene_path = "scenes/main.stratium";
            std::copy(scene_path.begin(), scene_path.end(), editor.m_scene_path.begin());
            editor.m_scene_path[scene_path.size()] = '\0';
        }

        static void SetAssetDirectory(
            Editor& editor, const std::filesystem::path& directory)
        {
            editor.m_asset_directory = directory;
        }

        static void SetSelectedAssetPath(
            Editor& editor, const std::filesystem::path& path)
        {
            editor.m_selected_asset_path = path;
        }

        static bool PlaySelectedAudioPreview(Editor& editor)
        {
            return editor.PlaySelectedAudioPreview();
        }

        static bool StopAudioPreview(Editor& editor)
        {
            return editor.StopAudioPreview();
        }

        static bool HasAudioPreview(const Editor& editor)
        {
            return static_cast<bool>(editor.m_audio_preview_sound);
        }

        static void SetDirty(Editor& editor, bool dirty)
        {
            editor.m_dirty = dirty;
        }

        static bool IsDirty(const Editor& editor)
        {
            return editor.m_dirty;
        }

        static std::string ScenePath(const Editor& editor)
        {
            return editor.m_scene_path.data();
        }

        static void ShowNewSceneConfirmation(Editor& editor)
        {
            editor.m_show_new_scene_confirmation = true;
        }

        static void ShowLoadSceneConfirmation(
            Editor& editor, std::string scene_path)
        {
            editor.m_pending_scene_path = std::move(scene_path);
            editor.m_show_load_scene_confirmation = true;
        }

        static bool HasNewSceneConfirmation(const Editor& editor)
        {
            return editor.m_show_new_scene_confirmation;
        }

        static bool HasLoadSceneConfirmation(const Editor& editor)
        {
            return editor.m_show_load_scene_confirmation;
        }

        static bool ConfirmNewScene(Editor& editor, bool save_current_scene)
        {
            return editor.ConfirmNewScene(save_current_scene);
        }

        static bool ConfirmLoadScene(Editor& editor, bool save_current_scene)
        {
            return editor.ConfirmLoadScene(save_current_scene);
        }

        static void CancelNewSceneConfirmation(Editor& editor)
        {
            editor.CancelNewSceneConfirmation();
        }

        static void CancelLoadSceneConfirmation(Editor& editor)
        {
            editor.CancelLoadSceneConfirmation();
        }

        static bool StartPlaySession(Editor& editor)
        {
            return editor.StartPlaySession();
        }

        static bool StopPlaySession(Editor& editor)
        {
            return editor.StopPlaySession();
        }

        static void SetSceneMode(Editor& editor, Editor::SceneMode mode)
        {
            editor.m_scene_mode = mode;
        }

        static void SetPendingNewSceneMode(Editor& editor, Editor::SceneMode mode)
        {
            editor.m_pending_new_scene_mode = mode;
        }

        static Editor::SceneMode SceneMode(const Editor& editor)
        {
            return editor.m_scene_mode;
        }

        static std::size_t MeshCount(const Editor& editor)
        {
            return editor.m_gltf_meshes.size();
        }

        static std::size_t TextureCount(const Editor& editor)
        {
            return editor.m_gltf_textures.size();
        }

        static bool IsAlphaBlended(
            const Editor& editor, std::string_view mesh_asset_id)
        {
            const auto found =
                editor.m_gltf_mesh_alpha_blending.find(
                    std::string{mesh_asset_id});
            return found != editor.m_gltf_mesh_alpha_blending.end() &&
                   found->second;
        }

        static std::pair<Graphics::MeshHandle, Graphics::TextureHandle>
        GetHandles(const Editor& editor, std::string_view mesh_asset_id)
        {
            const auto mesh = editor.m_gltf_meshes.find(std::string{mesh_asset_id});
            if (mesh == editor.m_gltf_meshes.end()) {
                return {};
            }
            const auto texture =
                editor.m_gltf_mesh_textures.find(std::string{mesh_asset_id});
            return {
                mesh->second,
                texture == editor.m_gltf_mesh_textures.end()
                    ? Graphics::TextureHandle{}
                    : texture->second};
        }
    };

} // namespace Stratium::Editor::Detail

namespace {

    using namespace Stratium;
    using EditorInstance = Stratium::Editor::Editor;
    namespace EditorTestAccess = Stratium::Editor::Detail;

    constexpr std::array<std::byte, 68> EmbeddedPng{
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

    class TemporaryDirectory {
    public:
        TemporaryDirectory()
        {
            const auto nonce = std::chrono::steady_clock::now()
                                   .time_since_epoch()
                                   .count();
            m_path = std::filesystem::temp_directory_path() /
                     ("StratiumEngine.Editor.Gltf.GPU.Tests-" +
                      std::to_string(nonce));
            std::filesystem::create_directories(m_path);
        }

        ~TemporaryDirectory()
        {
            std::error_code error;
            std::filesystem::remove_all(m_path, error);
        }

        const std::filesystem::path& Path() const noexcept
        {
            return m_path;
        }

    private:
        std::filesystem::path m_path;
    };

    void Check(bool condition, const std::string& message)
    {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    void AppendUint32(std::vector<std::byte>& bytes, std::uint32_t value)
    {
        for (std::size_t shift = 0; shift < 32; shift += 8) {
            bytes.push_back(static_cast<std::byte>((value >> shift) & 0xFFu));
        }
    }

    std::vector<std::byte> BuildTexturedGlb(
        bool append_unsupported_primitive, bool blend_material = false)
    {
        std::string json =
            "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
            "\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
            "\"meshes\":[{\"primitives\":[{\"attributes\":{"
            "\"POSITION\":0,\"TEXCOORD_0\":1},\"material\":0}";
        if (append_unsupported_primitive) {
            json +=
                ",{\"attributes\":{\"POSITION\":0,\"TEXCOORD_0\":1},"
                "\"material\":1}";
        }
        json +=
            "]}],\"materials\":[{\"alphaMode\":\"" +
            std::string{blend_material ? "BLEND" : "MASK"} + "\","
            "\"alphaCutoff\":0.4,\"pbrMetallicRoughness\":{"
            "\"baseColorFactor\":[0.25,0.5,0.75,0.8],"
            "\"baseColorTexture\":{\"index\":0}}}";
        if (append_unsupported_primitive) {
            json +=
                ",{\"alphaMode\":\"BLEND\",\"pbrMetallicRoughness\":{"
                "\"baseColorTexture\":{\"index\":0,\"texCoord\":1}}}";
        }
        json +=
            "],\"textures\":[{\"source\":0}],"
            "\"images\":[{\"bufferView\":2,\"mimeType\":\"image/png\"}],"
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
        constexpr float vertices[] = {
            0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f,
            1.0f, 0.0f,
            0.0f, 1.0f};
        for (const float value : vertices) {
            AppendUint32(binary, std::bit_cast<std::uint32_t>(value));
        }
        binary.insert(binary.end(), EmbeddedPng.begin(), EmbeddedPng.end());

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

    void WriteBytes(
        const std::filesystem::path& path,
        std::span<const std::byte> bytes)
    {
        std::ofstream file(path, std::ios::binary);
        if (!file) {
            throw std::runtime_error("Could not create GLB fixture: " +
                                     path.string());
        }
        file.write(
            reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
        if (!file) {
            throw std::runtime_error("Could not write GLB fixture: " +
                                     path.string());
        }
    }

    void WriteText(
        const std::filesystem::path& path, std::string_view contents)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file) {
            throw std::runtime_error(
                "Could not create fixture file: " + path.string());
        }
        file.write(
            contents.data(), static_cast<std::streamsize>(contents.size()));
        if (!file) {
            throw std::runtime_error(
                "Could not write fixture file: " + path.string());
        }
    }

    void TestImportRollbackAndSceneReopen()
    {
        TemporaryDirectory temporary_directory;
        const auto asset_root = temporary_directory.Path() / "assets";
        std::filesystem::create_directories(asset_root / "models");
        const auto jpeg_fixture = Graphics::TestFixtures::MakeJpeg();
        constexpr std::array<std::byte, 4> KtxPixels{
            std::byte{0x20}, std::byte{0x40},
            std::byte{0x60}, std::byte{0xFF}};
        const auto ktx_fixture =
            Graphics::TestFixtures::MakeKtx2(1, 1, KtxPixels);
        WriteBytes(
            asset_root / "models" / "rollback.glb",
            BuildTexturedGlb(true));
        WriteBytes(
            asset_root / "models" / "textured.glb",
            BuildTexturedGlb(false));
        WriteBytes(
            asset_root / "models" / "blended.glb",
            BuildTexturedGlb(false, true));
        WriteText(
            asset_root / "models" / "painted.obj",
            "mtllib painted.mtl\n"
            "v 0 0 0\n"
            "v 1 0 0\n"
            "v 0 1 0\n"
            "usemtl painted\n"
            "f -3 -2 -1\n");
        WriteText(
            asset_root / "models" / "painted.mtl",
            "newmtl painted\n"
            "Kd 0.8 0.2 0.1\n"
            "Tr 0.25\n");
        WriteBytes(asset_root / "sprite.JPG", jpeg_fixture);
        WriteBytes(asset_root / "texture.ktx2", ktx_fixture);
        std::filesystem::copy_file(
            std::filesystem::path{STRATIUM_TEST_PROJECT_ROOT} /
                "assets" / "models" / "TrafficCone.glb",
            asset_root / "models" / "TrafficCone.glb");

        Engine engine;
        Graphics::RendererConfig renderer_config;
        renderer_config.window_title = "Stratium GLB GPU integration test";
        renderer_config.window_width = 640;
        renderer_config.window_height = 480;
        Check(engine.Initialize(renderer_config),
            "Engine/Vulkan initialization failed: " + engine.GetLastError());
        struct ShutdownEngine {
            Engine& engine;
            ~ShutdownEngine()
            {
                engine.Shutdown();
            }
        } shutdown_engine{engine};

        Check(
            engine.GetAssets().Initialize({asset_root}),
            "Temporary AssetManager initialization failed: " +
                engine.GetAssets().GetLastError());
        auto& renderer = engine.GetRenderer();
        constexpr std::array<Graphics::Vertex3D, 3> sentinel_vertices{{
            {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}},
            {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
            {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}}};
        const auto sentinel_mesh = renderer.CreateMesh(sentinel_vertices);
        Check(static_cast<bool>(sentinel_mesh),
            "Could not reserve a mesh handle before rollback test.");
        const auto sentinel_texture = renderer.CreateTextureFromPNG(EmbeddedPng);
        Check(renderer.IsTextureValid(sentinel_texture),
            "Could not reserve a texture handle before rollback test.");

        std::string saved_scene;
        std::string saved_obj_scene;
        Graphics::MeshHandle imported_mesh;
        Graphics::TextureHandle imported_texture;
        Graphics::MeshHandle imported_blended_mesh;
        Graphics::TextureHandle imported_blended_texture;
        Graphics::MeshHandle imported_obj_mesh;
        {
            EditorInstance editor{
                engine, temporary_directory.Path() / "preferences"};
            Check(
                !EditorTestAccess::EditorIntegrationTestAccess::LoadGltfAsset(
                    editor, "models/rollback.glb"),
                "An unsupported second primitive should fail the GLB import.");
            Check(
                editor.GetLastError().find("only TEXCOORD_0") !=
                    std::string::npos,
                "Failed GLB import should report the unsupported texture coordinates.");
            Check(
                EditorTestAccess::EditorIntegrationTestAccess::MeshCount(editor) ==
                        0 &&
                    EditorTestAccess::EditorIntegrationTestAccess::TextureCount(
                        editor) == 0,
                "Failed GLB import must leave the Editor resource cache empty.");

            const auto asset_probe =
                engine.GetAssets().Load("models/rollback.glb");
            Check(static_cast<bool>(asset_probe),
                "Failed GLB import must release its AssetManager reference.");
            Check(engine.GetAssets().Unload(asset_probe),
                "Could not release the AssetManager rollback probe.");

            const auto mesh_probe = renderer.CreateMesh(sentinel_vertices);
            Check(mesh_probe && mesh_probe.index == sentinel_mesh.index + 1 &&
                      mesh_probe.generation == 2,
                "Failed GLB import did not release its partial GPU mesh.");
            const auto texture_probe =
                renderer.CreateTextureFromPNG(EmbeddedPng);
            Check(
                renderer.IsTextureValid(texture_probe) &&
                    texture_probe.index == sentinel_texture.index + 1 &&
                    texture_probe.generation == 2,
                "Failed GLB import did not release its partial GPU texture.");
            Check(renderer.DestroyMesh(mesh_probe),
                "Could not release mesh rollback probe.");
            Check(renderer.DestroyTexture(texture_probe),
                "Could not release texture rollback probe.");

            const auto jpeg_texture =
                renderer.CreateTextureFromJPEG(jpeg_fixture);
            Check(renderer.IsTextureValid(jpeg_texture),
                "Could not upload a JPEG texture through the renderer.");
            const auto ktx_texture =
                renderer.CreateTextureFromKTX2(ktx_fixture);
            Check(renderer.IsTextureValid(ktx_texture),
                "Could not upload a KTX2 texture through the renderer.");
            Check(renderer.DestroyTexture(jpeg_texture) &&
                      renderer.DestroyTexture(ktx_texture),
                "Could not release JPEG/KTX2 texture uploads.");

            const auto jpeg_sprite =
                EditorTestAccess::EditorIntegrationTestAccess::
                    LoadSpriteTexture(editor, "sprite.JPG");
            const auto ktx_sprite =
                EditorTestAccess::EditorIntegrationTestAccess::
                    LoadSpriteTexture(editor, "texture.ktx2");
            Check(renderer.IsTextureValid(jpeg_sprite) &&
                      renderer.IsTextureValid(ktx_sprite),
                "Editor should load JPEG and KTX2 assets as sprite textures.");

            Check(
                EditorTestAccess::EditorIntegrationTestAccess::LoadGltfAsset(
                    editor, "models/textured.glb"),
                "Embedded textured GLB import failed: " + editor.GetLastError());
            Check(
                EditorTestAccess::EditorIntegrationTestAccess::MeshCount(editor) ==
                        1 &&
                    EditorTestAccess::EditorIntegrationTestAccess::TextureCount(
                        editor) == 1,
                "Successful GLB import should cache one mesh and texture.");
            Check(
                EditorTestAccess::EditorIntegrationTestAccess::LoadGltfAsset(
                    editor, "models/textured.glb") &&
                    EditorTestAccess::EditorIntegrationTestAccess::MeshCount(
                        editor) == 1 &&
                    EditorTestAccess::EditorIntegrationTestAccess::TextureCount(
                        editor) == 1,
                "Reloading a cached GLB should not duplicate GPU resources.");

            EditorTestAccess::EditorIntegrationTestAccess::
                CreateEntitiesFromGltfAsset(
                editor, "models/textured.glb");
            const auto mesh_id = "gltf://models/textured.glb#0/0";
            const auto handles =
                EditorTestAccess::EditorIntegrationTestAccess::GetHandles(
                    editor, mesh_id);
            imported_mesh = handles.first;
            imported_texture = handles.second;
            Check(renderer.IsMeshValid(imported_mesh),
                "Imported scene mesh handle should be valid.");
            Check(renderer.IsTextureValid(imported_texture),
                "Imported scene texture handle should be valid.");

            Check(
                EditorTestAccess::EditorIntegrationTestAccess::LoadGltfAsset(
                    editor, "models/blended.glb"),
                "BLEND GLB import failed: " + editor.GetLastError());
            Check(
                EditorTestAccess::EditorIntegrationTestAccess::IsAlphaBlended(
                    editor, "gltf://models/blended.glb#0/0"),
                "Imported BLEND material should retain its alpha mode.");
            EditorTestAccess::EditorIntegrationTestAccess::
                CreateEntitiesFromGltfAsset(
                    editor, "models/blended.glb", {0.0f, 0.0f, 0.25f});
            const auto blended_handles =
                EditorTestAccess::EditorIntegrationTestAccess::GetHandles(
                    editor, "gltf://models/blended.glb#0/0");
            imported_blended_mesh = blended_handles.first;
            imported_blended_texture = blended_handles.second;
            Check(renderer.IsMeshValid(imported_blended_mesh),
                "Imported BLEND mesh handle should be valid.");
            Check(renderer.IsTextureValid(imported_blended_texture),
                "Imported BLEND texture handle should be valid.");

            std::string serialize_error;
            Check(
                SceneSerializer::Serialize(
                    engine.GetWorld(), saved_scene, serialize_error),
                "Could not serialize the imported GLB scene: " +
                    serialize_error);

            Check(
                EditorTestAccess::EditorIntegrationTestAccess::LoadObjAsset(
                    editor, "models/painted.obj"),
                "OBJ/MTL import failed: " + editor.GetLastError());
            Check(
                EditorTestAccess::EditorIntegrationTestAccess::ObjMeshCount(
                    editor) == 1 &&
                    EditorTestAccess::EditorIntegrationTestAccess::
                        IsObjAlphaBlended(
                            editor, "obj://models/painted.obj#0"),
                "OBJ import should cache its mesh and MTL opacity.");
            EditorTestAccess::EditorIntegrationTestAccess::
                CreateEntitiesFromObjAsset(
                    editor, "models/painted.obj", {0.0f, 0.0f, 0.5f});
            imported_obj_mesh =
                EditorTestAccess::EditorIntegrationTestAccess::GetObjMesh(
                    editor, "obj://models/painted.obj#0");
            Check(renderer.IsMeshValid(imported_obj_mesh),
                "Imported OBJ GPU mesh should be valid.");
            bool found_obj_component = false;
            for (const auto entity :
                 engine.GetWorld().GetRegistry().GetAliveEntities()) {
                const auto* mesh = engine.GetWorld().GetRegistry()
                                       .TryGet<Graphics::MeshRender>(entity);
                if (mesh &&
                    mesh->asset_id == "obj://models/painted.obj#0") {
                    found_obj_component =
                        mesh->mesh.index == imported_obj_mesh.index &&
                        mesh->mesh.generation ==
                            imported_obj_mesh.generation &&
                        mesh->alpha_blended;
                }
            }
            Check(found_obj_component,
                "OBJ entity should use its cached mesh and opacity mode.");
            Check(
                SceneSerializer::Serialize(
                    engine.GetWorld(), saved_obj_scene, serialize_error),
                "Could not serialize the imported OBJ scene: " +
                    serialize_error);

            Check(
                EditorTestAccess::EditorIntegrationTestAccess::LoadGltfAsset(
                    editor, "models/TrafficCone.glb"),
                "The real project GLB sample failed to import: " +
                    editor.GetLastError());
            Check(
                EditorTestAccess::EditorIntegrationTestAccess::MeshCount(editor) >
                    2,
                "The real project GLB should contribute static mesh parts.");
        }
        Check(!renderer.IsMeshValid(imported_mesh),
            "Editor destruction should release imported GLB meshes.");
        Check(!renderer.IsTextureValid(imported_texture),
            "Editor destruction should release imported GLB textures.");
        Check(!renderer.IsMeshValid(imported_blended_mesh),
            "Editor destruction should release imported BLEND meshes.");
        Check(!renderer.IsTextureValid(imported_blended_texture),
            "Editor destruction should release imported BLEND textures.");
        Check(!renderer.IsMeshValid(imported_obj_mesh),
            "Editor destruction should release imported OBJ meshes.");

        std::string scene_error;
        Check(
            SceneSerializer::Deserialize(
                engine.GetWorld(), saved_scene, scene_error),
            "Could not restore serialized GLB scene: " + scene_error);
        Check(
            SceneSerializer::Deserialize(
                engine.GetWorld(), saved_obj_scene, scene_error),
            "Could not restore serialized OBJ scene: " + scene_error);
        const auto entities = engine.GetWorld().GetRegistry().GetAliveEntities();
        Check(entities.size() == 3,
            "Scene reopen should restore GLB and OBJ model entities.");
        for (const auto entity : entities) {
            Check(
                !engine.GetWorld().GetRegistry()
                     .Get<Graphics::MeshRender>(entity)
                     .mesh,
                "Scene serialization must not restore stale GPU mesh handles.");
        }

        {
            EditorInstance reopened_editor{
                engine, temporary_directory.Path() / "preferences"};
            EditorTestAccess::EditorIntegrationTestAccess::ResolveGltfMeshes(
                reopened_editor);
            EditorTestAccess::EditorIntegrationTestAccess::ResolveObjMeshes(
                reopened_editor);
            bool found_blended_mesh = false;
            bool found_obj_mesh = false;
            for (const auto entity : entities) {
                const auto& mesh = engine.GetWorld().GetRegistry()
                                       .Get<Graphics::MeshRender>(entity);
                if (mesh.asset_id == "obj://models/painted.obj#0") {
                    Check(renderer.IsMeshValid(mesh.mesh),
                        "Scene reopen should rebuild the imported OBJ mesh.");
                    found_obj_mesh = mesh.alpha_blended;
                    continue;
                }
                Check(renderer.IsMeshValid(mesh.mesh),
                    "Scene reopen should rebuild the imported GPU mesh.");
                Check(renderer.IsTextureValid(mesh.texture),
                    "Scene reopen should rebuild and rebind its base-color texture.");
                if (mesh.asset_id == "gltf://models/blended.glb#0/0") {
                    found_blended_mesh = mesh.alpha_blended;
                }
            }
            Check(found_blended_mesh,
                "Scene reopen should restore the imported BLEND material mode.");
            Check(found_obj_mesh,
                "Scene reopen should restore the OBJ MTL opacity mode.");

            constexpr std::array sample_counts{
                SDL_GPU_SAMPLECOUNT_1, SDL_GPU_SAMPLECOUNT_2,
                SDL_GPU_SAMPLECOUNT_4, SDL_GPU_SAMPLECOUNT_8};
            std::size_t rendered_sample_counts = 0;
            for (const auto sample_count : sample_counts) {
                if (!renderer.SupportsMSAASampleCount(sample_count)) {
                    continue;
                }
                Check(renderer.SetMSAASampleCount(sample_count),
                    "Could not configure renderer sample count: " +
                        renderer.GetLastError());
                const auto frame = engine.BeginFrame(
                    glm::mat4{1.0f},
                    Graphics::Viewport{0.0f, 0.0f, 640.0f, 480.0f});
                Check(frame == Graphics::FrameResult::Ready,
                    "Textured GLB scene could not begin a GPU render frame: " +
                        engine.GetLastError());
                Check(engine.EndFrame(),
                    "Textured GLB scene could not submit a GPU render frame: " +
                        renderer.GetLastError());
                ++rendered_sample_counts;
            }
            Check(rendered_sample_counts > 0,
                "Renderer did not report support for its baseline sample count.");
        }

        Check(renderer.DestroyMesh(sentinel_mesh),
            "Could not release sentinel mesh.");
        Check(renderer.DestroyTexture(sentinel_texture),
            "Could not release sentinel texture.");
    }

    void TestEditorSceneTransitionsAndPlayRestore(
        Engine& engine, const std::filesystem::path& project_root)
    {
        std::filesystem::create_directories(project_root / "assets");
        std::filesystem::create_directories(project_root / "scenes");
        Check(engine.GetWorld().Clear(),
            "Could not clear the world before editor transition tests.");
        Check(engine.SetPaused(true),
            "Could not pause the Engine before editor transition tests.");

        World target_world;
        target_world.AddTransform(target_world.CreateEntity("Loaded Target"));
        std::string error;
        const auto target_scene_path =
            project_root / "scenes" / "target.stratium";
        const bool target_saved =
            SceneSerializer::Save(target_world, target_scene_path, error);
        Check(target_saved,
            "Could not create target scene fixture '" +
                target_scene_path.string() + "': " + error);
        World second_target_world;
        second_target_world.AddTransform(
            second_target_world.CreateEntity("Second Target"));
        Check(
            SceneSerializer::Save(
                second_target_world,
                project_root / "scenes" / "second_target.stratium", error),
            "Could not create the second target scene fixture: " + error);

        EditorInstance editor{engine, project_root / "preferences"};
        EditorTestAccess::EditorIntegrationTestAccess::ConfigureProject(
            editor, project_root);
        const auto initial_entity = engine.GetWorld().CreateEntity("Initial Scene");
        engine.GetWorld().AddTransform(initial_entity).SetLocalPosition(
            {1.0f, 2.0f, 3.0f});
        EditorTestAccess::EditorIntegrationTestAccess::SetDirty(editor, true);

        EditorTestAccess::EditorIntegrationTestAccess::
            ShowNewSceneConfirmation(editor);
        EditorTestAccess::EditorIntegrationTestAccess::
            CancelNewSceneConfirmation(editor);
        Check(
            !EditorTestAccess::EditorIntegrationTestAccess::
                HasNewSceneConfirmation(editor) &&
                EditorTestAccess::EditorIntegrationTestAccess::IsDirty(editor) &&
                engine.GetWorld().EntityCount() == 1 &&
                EditorTestAccess::EditorIntegrationTestAccess::ScenePath(editor) ==
                    "scenes/main.stratium",
            "Canceling New Scene must preserve the current scene and dirty state.");

        EditorTestAccess::EditorIntegrationTestAccess::
            ShowNewSceneConfirmation(editor);
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                ConfirmNewScene(editor, true),
            "Save-and-create should succeed: " + editor.GetLastError());
        Check(
            std::filesystem::exists(
                project_root / "scenes" / "main.stratium") &&
                engine.GetWorld().EntityCount() == 3 &&
                engine.GetWorld().get_scene_type() ==
                    World::scene_type::two_dimensional &&
                EditorTestAccess::EditorIntegrationTestAccess::IsDirty(editor) &&
                !EditorTestAccess::EditorIntegrationTestAccess::
                    HasNewSceneConfirmation(editor) &&
                EditorTestAccess::EditorIntegrationTestAccess::ScenePath(editor) ==
                    "scenes/new_scene_2d.stratium",
            "Save-and-create should persist the old scene and create a 2D template scene.");
        bool new_scene_has_camera = false;
        bool new_scene_has_light = false;
        bool new_scene_has_quad = false;
        for (const auto entity :
             engine.GetWorld().GetRegistry().GetAliveEntities()) {
            new_scene_has_camera = new_scene_has_camera ||
                engine.GetWorld().GetRegistry().Has<
                    Graphics::camera_component>(entity);
            new_scene_has_light = new_scene_has_light ||
                engine.GetWorld().GetRegistry().Has<
                    Graphics::light_component>(entity);
            new_scene_has_quad = new_scene_has_quad ||
                engine.GetWorld().GetRegistry().Has<
                    Graphics::MeshRender2D>(entity);
        }
        Check(
            new_scene_has_camera && new_scene_has_light && new_scene_has_quad,
            "2D scene template should contain Camera, Light, and Quad.");
        World saved_main_scene;
        Check(
            SceneSerializer::Load(
                saved_main_scene,
                project_root / "scenes" / "main.stratium", error) &&
                saved_main_scene.EntityCount() == 1 &&
                saved_main_scene.GetEntityName(
                    saved_main_scene.GetRegistry().GetAliveEntities().front()) ==
                    "Initial Scene",
            "Save-and-create should persist the current scene contents.");

        Check(
            SceneSerializer::Save(
                target_world,
                project_root / "scenes" / "new_scene_2d.stratium", error),
            "Could not reserve the first generated scene path: " + error);
        const auto discarded_new_scene_entity =
            engine.GetWorld().CreateEntity("Discarded Before New Scene");
        engine.GetWorld().AddTransform(discarded_new_scene_entity);
        EditorTestAccess::EditorIntegrationTestAccess::
            ShowNewSceneConfirmation(editor);
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                ConfirmNewScene(editor, false),
            "Discard-and-create should succeed: " + editor.GetLastError());
        Check(
            engine.GetWorld().EntityCount() == 3 &&
                EditorTestAccess::EditorIntegrationTestAccess::IsDirty(editor) &&
                EditorTestAccess::EditorIntegrationTestAccess::ScenePath(editor) ==
                    "scenes/new_scene_2d_2.stratium" &&
                !std::filesystem::exists(
                    project_root / "scenes" / "new_scene_2d_2.stratium"),
            "Discard-and-create should replace the old scene with a new template.");

        const auto unsaved_entity =
            engine.GetWorld().CreateEntity("Unsaved Before Load");
        engine.GetWorld().AddTransform(unsaved_entity);
        EditorTestAccess::EditorIntegrationTestAccess::SetDirty(editor, true);
        EditorTestAccess::EditorIntegrationTestAccess::
            ShowLoadSceneConfirmation(editor, "scenes/target.stratium");
        EditorTestAccess::EditorIntegrationTestAccess::
            CancelLoadSceneConfirmation(editor);
        Check(
            !EditorTestAccess::EditorIntegrationTestAccess::
                HasLoadSceneConfirmation(editor) &&
                engine.GetWorld().EntityCount() == 4 &&
                engine.GetWorld().GetEntityName(unsaved_entity) ==
                    "Unsaved Before Load" &&
                EditorTestAccess::EditorIntegrationTestAccess::IsDirty(editor),
            "Canceling Load Scene must preserve unsaved edits.");

        EditorTestAccess::EditorIntegrationTestAccess::
            ShowLoadSceneConfirmation(editor, "scenes/target.stratium");
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                ConfirmLoadScene(editor, false),
            "Discard-and-load should succeed: " + editor.GetLastError());
        Check(
            engine.GetWorld().EntityCount() == 1 &&
                engine.GetWorld().GetEntityName(
                    engine.GetWorld().GetRegistry().GetAliveEntities().front()) ==
                    "Loaded Target" &&
                !EditorTestAccess::EditorIntegrationTestAccess::IsDirty(editor) &&
                !EditorTestAccess::EditorIntegrationTestAccess::
                    HasLoadSceneConfirmation(editor) &&
                EditorTestAccess::EditorIntegrationTestAccess::ScenePath(editor) ==
                    "scenes/target.stratium" &&
                !std::filesystem::exists(
                    project_root / "scenes" / "new_scene_2d_2.stratium"),
            "Discard-and-load should drop unsaved edits without saving them.");

        engine.GetWorld().AddTransform(
            engine.GetWorld().CreateEntity(
                "Saved Before Loading Second Scene"));
        EditorTestAccess::EditorIntegrationTestAccess::SetDirty(editor, true);
        EditorTestAccess::EditorIntegrationTestAccess::
            ShowLoadSceneConfirmation(editor, "scenes/second_target.stratium");
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                ConfirmLoadScene(editor, true),
            "Save-and-load should succeed: " + editor.GetLastError());
        Check(
            std::filesystem::exists(
                project_root / "scenes" / "target.stratium") &&
                engine.GetWorld().EntityCount() == 1 &&
                engine.GetWorld().GetEntityName(
                    engine.GetWorld().GetRegistry().GetAliveEntities().front()) ==
                    "Second Target" &&
                !EditorTestAccess::EditorIntegrationTestAccess::IsDirty(editor),
            "Save-and-load should persist edits before replacing the scene.");
        World saved_before_second_load;
        Check(
            SceneSerializer::Load(
                saved_before_second_load,
                project_root / "scenes" / "target.stratium", error) &&
                saved_before_second_load.EntityCount() == 2,
            "Save-and-load should preserve all current entities before loading.");

        const auto audio_directory = project_root / "assets" / "audio";
        std::filesystem::create_directories(audio_directory);
        const auto ogg_fixture =
            std::filesystem::path{STRATIUM_TEST_PROJECT_ROOT} /
            "modules" / "audio" / "tests" / "fixtures" / "tone.ogg";
        const auto preview_path = audio_directory / "tone.ogg";
        std::filesystem::copy_file(
            ogg_fixture, preview_path,
            std::filesystem::copy_options::overwrite_existing);
        EditorTestAccess::EditorIntegrationTestAccess::SetSelectedAssetPath(
            editor, preview_path);
        const bool preview_started =
            EditorTestAccess::EditorIntegrationTestAccess::
                PlaySelectedAudioPreview(editor);
        Check(
            preview_started,
            "Editor should preview an OGG asset from project assets: " +
                editor.GetLastError());
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                HasAudioPreview(editor),
            "Editor should retain the preview handle while playback is active.");
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                StopAudioPreview(editor) &&
                !EditorTestAccess::EditorIntegrationTestAccess::
                    HasAudioPreview(editor),
            "Editor should stop and release the audio preview.");

        const auto play_entity = engine.GetWorld().GetRegistry()
                                     .GetAliveEntities().front();
        engine.GetWorld().SetEntityName(play_entity, "Edit Scene Entity");
        engine.GetWorld().TryGetTransform(play_entity)->SetLocalPosition(
            {4.0f, 5.0f, 6.0f});
        const auto scripts_directory = project_root / "assets" / "scripts";
        std::filesystem::create_directories(scripts_directory);
        {
            std::ofstream script{scripts_directory / "play_path_test.lua",
                                 std::ios::binary};
            script << R"(
                local Stratium = require("stratium")
                function on_start(self)
                    Stratium.Transform.set_position(
                        self, Stratium.Math.vec3(7, 8, 9))
                end
            )";
        }
        engine.GetWorld().GetRegistry().Emplace<LuaScriptComponent>(
            play_entity,
            LuaScriptComponent{"assets/scripts/play_path_test.lua", true});
        EditorTestAccess::EditorIntegrationTestAccess::SetAssetDirectory(
            editor, scripts_directory);
        EditorTestAccess::EditorIntegrationTestAccess::SetDirty(editor, true);
        EditorTestAccess::EditorIntegrationTestAccess::SetSceneMode(
            editor, EditorInstance::SceneMode::ThreeD);
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                StartPlaySession(editor),
            "Play session should start from a paused edit scene: " +
                editor.GetLastError());
        Check(!engine.IsPaused(),
            "Starting Play should unpause the Engine.");
        Check(
            engine.GetWorld().TryGetTransform(play_entity)->GetLocalPosition() ==
                glm::vec3{7.0f, 8.0f, 9.0f},
            "Play must resolve Lua asset IDs from the project assets root even "
            "when the Content Browser is inside a subdirectory.");
        Check(engine.GetWorld().DestroyEntity(play_entity),
            "Could not mutate the runtime scene during Play.");
        engine.GetWorld().CreateEntity("Runtime-Only Entity");
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                StopPlaySession(editor),
            "Stop should restore the edit scene: " + editor.GetLastError());
        const auto restored_entities =
            engine.GetWorld().GetRegistry().GetAliveEntities();
        Check(
            engine.IsPaused() && restored_entities.size() == 1 &&
                engine.GetWorld().GetEntityName(restored_entities.front()) ==
                    "Edit Scene Entity" &&
                engine.GetWorld().TryGetTransform(restored_entities.front()) !=
                    nullptr &&
                engine.GetWorld().TryGetTransform(restored_entities.front())
                        ->GetLocalPosition() == glm::vec3{4.0f, 5.0f, 6.0f} &&
                EditorTestAccess::EditorIntegrationTestAccess::IsDirty(editor) &&
                EditorTestAccess::EditorIntegrationTestAccess::SceneMode(editor) ==
                    EditorInstance::SceneMode::ThreeD,
            "Stop should restore the edit snapshot, dirty state, and scene mode.");

        EditorTestAccess::EditorIntegrationTestAccess::
            SetPendingNewSceneMode(editor, EditorInstance::SceneMode::ThreeD);
        EditorTestAccess::EditorIntegrationTestAccess::
            ShowNewSceneConfirmation(editor);
        Check(
            EditorTestAccess::EditorIntegrationTestAccess::
                ConfirmNewScene(editor, false),
            "3D scene template should be created: " + editor.GetLastError());
        const auto template_entities =
            engine.GetWorld().GetRegistry().GetAliveEntities();
        bool has_camera = false;
        bool has_light = false;
        bool has_cube = false;
        for (const auto entity : template_entities) {
            has_camera = has_camera || engine.GetWorld().GetRegistry().Has<
                Graphics::camera_component>(entity);
            has_light = has_light || engine.GetWorld().GetRegistry().Has<
                Graphics::light_component>(entity);
            has_cube = has_cube || engine.GetWorld().GetRegistry().Has<
                Graphics::MeshRender>(entity);
        }
        Check(
            engine.GetWorld().get_scene_type() ==
                    World::scene_type::three_dimensional &&
                template_entities.size() == 3 && has_camera && has_light &&
                has_cube &&
                EditorTestAccess::EditorIntegrationTestAccess::ScenePath(editor) ==
                    "scenes/new_scene_3d.stratium",
            "3D scene template should contain Camera, Light, and Cube only.");
    }

} // namespace

int main()
{
    try {
        TestImportRollbackAndSceneReopen();
        TemporaryDirectory temporary_directory;
        Engine engine;
        Graphics::RendererConfig renderer_config;
        renderer_config.window_title = "Stratium Editor workflow integration test";
        renderer_config.window_width = 640;
        renderer_config.window_height = 480;
        Check(engine.Initialize(renderer_config),
            "Engine/Vulkan initialization failed for workflow test: " +
                engine.GetLastError());
        struct ShutdownEngine {
            Engine& engine;
            ~ShutdownEngine()
            {
                engine.Shutdown();
            }
        } shutdown_engine{engine};
        const auto project_root = temporary_directory.Path();
        std::filesystem::create_directories(project_root / "assets");
        Check(
            engine.GetAssets().Initialize({project_root / "assets"}),
            "Temporary workflow AssetManager initialization failed: " +
                engine.GetAssets().GetLastError());
        TestEditorSceneTransitionsAndPlayRestore(engine, project_root);
    } catch (const std::exception& exception) {
        std::cerr << "Editor GLB GPU integration test failed: "
                  << exception.what() << '\n';
        return 1;
    }
    std::cout
        << "Editor GLB GPU and scene workflow integration tests passed.\n";
    return 0;
}
