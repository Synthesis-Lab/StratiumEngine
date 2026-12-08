#include "StratiumEngine/Editor/Editor.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "GltfAssetParser.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Stratium::Editor {
    namespace {

        constexpr std::string_view GltfAssetPrefix = "gltf://";

        bool GetGltfAssetPath(
            std::string_view asset_id, std::string_view& asset_path)
        {
            if (!asset_id.starts_with(GltfAssetPrefix)) {
                return false;
            }
            const auto body = asset_id.substr(GltfAssetPrefix.size());
            const auto separator = body.find('#');
            if (separator == std::string_view::npos || separator == 0 ||
                separator + 1 >= body.size()) {
                return false;
            }
            asset_path = body.substr(0, separator);
            return true;
        }

        std::string NormalizeGltfAssetPath(std::string_view path)
        {
            const auto relative = std::filesystem::path{path}.lexically_normal();
            if (relative.empty() || relative.is_absolute() ||
                relative.has_root_name() || *relative.begin() == "..") {
                return {};
            }
            auto extension = relative.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            return extension == ".glb" ? relative.generic_string() : std::string{};
        }

    } // namespace

    void Editor::QueueGltfFromAsset(
        std::string asset_path, const glm::vec3& placement_position)
    {
        const auto normalized_path = NormalizeGltfAssetPath(asset_path);
        if (normalized_path.empty()) {
            SetLastError(
                "Model asset must be a binary glTF (.glb) inside the assets directory.");
            return;
        }
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before placing a 3D model.");
            return;
        }
        m_pending_gltf_asset_path = normalized_path;
        m_pending_gltf_position = placement_position;
        PushOutput("Queued glTF model import from " + m_pending_gltf_asset_path + ".");
    }

    bool Editor::LoadGltfAsset(std::string_view requested_asset_path)
    {
        const auto asset_path = NormalizeGltfAssetPath(requested_asset_path);
        if (asset_path.empty()) {
            SetLastError("glTF model path must be a project-relative .glb asset.");
            return false;
        }
        if (std::find(
                m_loaded_gltf_assets.begin(), m_loaded_gltf_assets.end(),
                asset_path) != m_loaded_gltf_assets.end()) {
            return true;
        }

        auto& assets = m_engine.GetAssets();
        const auto asset = assets.Load(asset_path);
        if (!asset) {
            SetLastError(
                "Could not load glTF asset '" + asset_path + "': " +
                assets.GetLastError());
            return false;
        }
        const auto* asset_data = assets.Get(asset);
        if (!asset_data) {
            const bool unloaded = assets.Unload(asset);
            SetLastError(
                "Loaded glTF asset could not be accessed." +
                (unloaded
                     ? std::string{}
                     : " Asset cleanup failed: " + assets.GetLastError()));
            return false;
        }
        const auto bytes = asset_data->GetBytes();
        std::vector<std::pair<std::string, Graphics::MeshHandle>> imported_meshes;
        const auto fail_import = [&](std::string message) {
            auto& renderer = m_engine.GetRenderer();
            for (const auto& [id, mesh] : imported_meshes) {
                (void)id;
                if (renderer.IsMeshValid(mesh) &&
                    !renderer.DestroyMesh(mesh)) {
                    message +=
                        " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            if (!assets.Unload(asset)) {
                message += " Asset cleanup failed: " + assets.GetLastError();
            }
            SetLastError(std::move(message));
            return false;
        };
        auto& renderer = m_engine.GetRenderer();
        std::string parse_error;
        const auto upload_mesh =
            [&renderer, &imported_meshes](
                Detail::ImportedGltfMesh&& parsed_mesh,
                std::string& error) {
                imported_meshes.reserve(imported_meshes.size() + 1);
                const auto mesh = renderer.CreateMesh(parsed_mesh.vertices);
                if (!mesh) {
                    error =
                        "Could not upload imported glTF geometry: " +
                        renderer.GetLastError();
                    return false;
                }
                imported_meshes.emplace_back(
                    std::move(parsed_mesh.asset_id), mesh);
                return true;
            };
        if (!Detail::ParseGltfMeshes(
                asset_path, bytes, upload_mesh, parse_error)) {
            return fail_import(std::move(parse_error));
        }
        const auto supported_primitive_count = imported_meshes.size();
        if (!assets.Unload(asset)) {
            std::string error =
                "Could not release imported GLB data: " + assets.GetLastError();
            for (const auto& [id, mesh] : imported_meshes) {
                (void)id;
                if (renderer.IsMeshValid(mesh) &&
                    !renderer.DestroyMesh(mesh)) {
                    error += " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            SetLastError(std::move(error));
            return false;
        }
        try {
            m_gltf_meshes.reserve(m_gltf_meshes.size() + imported_meshes.size());
            for (const auto& [id, mesh] : imported_meshes) {
                if (!m_gltf_meshes.emplace(id, mesh).second) {
                    throw std::runtime_error(
                        "A glTF mesh asset ID is already registered.");
                }
            }
        } catch (const std::exception& exception) {
            std::string error =
                "Could not cache imported glTF meshes: " +
                std::string{exception.what()};
            for (auto& [id, mesh] : imported_meshes) {
                m_gltf_meshes.erase(id);
                if (renderer.IsMeshValid(mesh) &&
                    !renderer.DestroyMesh(mesh)) {
                    error += " GPU rollback failed: " +
                             renderer.GetLastError();
                }
            }
            SetLastError(std::move(error));
            return false;
        }
        m_loaded_gltf_assets.push_back(asset_path);
        PushOutput(
            "Imported " + asset_path + " (" +
            std::to_string(supported_primitive_count) +
            " static triangle primitive(s)).");
        return true;
    }

    void Editor::CreateEntitiesFromGltfAsset(
        std::string_view asset_path, const glm::vec3& placement_position)
    {
        const auto asset_prefix =
            std::string{GltfAssetPrefix} + std::string{asset_path} + "#";
        std::vector<std::string> asset_ids;
        for (const auto& [asset_id, mesh] : m_gltf_meshes) {
            (void)mesh;
            if (asset_id.starts_with(asset_prefix)) {
                asset_ids.push_back(asset_id);
            }
        }
        std::sort(asset_ids.begin(), asset_ids.end());
        if (asset_ids.empty()) {
            SetLastError(
                "Imported GLB contains no renderable triangle primitives.");
            return;
        }
        auto& world = m_engine.GetWorld();
        std::vector<ECS::Entity> created_entities;
        try {
            for (std::size_t index = 0; index < asset_ids.size(); ++index) {
                const auto mesh = m_gltf_meshes.find(asset_ids[index]);
                if (mesh == m_gltf_meshes.end() ||
                    !m_engine.GetRenderer().IsMeshValid(mesh->second)) {
                    throw std::runtime_error(
                        "Imported glTF GPU mesh is no longer valid.");
                }
                const auto entity = world.CreateEntity(
                    std::filesystem::path{asset_path}.filename().string() +
                    " Part " + std::to_string(index + 1));
                created_entities.push_back(entity);
                world.AddTransform(entity).SetLocalPosition(placement_position);
                world.GetRegistry().Emplace<Graphics::MeshRender>(
                    entity,
                    Graphics::MeshRender{mesh->second, true, asset_ids[index]});
            }
        } catch (const std::exception& exception) {
            for (auto iterator = created_entities.rbegin();
                 iterator != created_entities.rend(); ++iterator) {
                if (!world.DestroyEntity(*iterator)) {
                    SetLastError(
                        "Could not roll back an incomplete GLB import: " +
                        world.GetLastError());
                }
            }
            SetLastError(
                "Could not add glTF model to the scene: " +
                std::string{exception.what()});
            return;
        }
        m_selected_entity = created_entities.back();
        m_scene_mode = SceneMode::ThreeD;
        MarkSceneChanged();
        PushOutput(
            "Added " + std::to_string(created_entities.size()) +
            " model part(s) from " + std::string{asset_path} + ".");
    }

    void Editor::ResolveGltfMeshes()
    {
        m_gltf_resolution_pending = false;
        auto& registry = m_engine.GetWorld().GetRegistry();
        registry.Each<Transform, Graphics::MeshRender>(
            [this](ECS::Entity, Transform&, Graphics::MeshRender& mesh) {
                std::string_view asset_path;
                if (!GetGltfAssetPath(mesh.asset_id, asset_path)) {
                    return;
                }
                if (!LoadGltfAsset(asset_path)) {
                    return;
                }
                const auto found = m_gltf_meshes.find(mesh.asset_id);
                if (found != m_gltf_meshes.end()) {
                    mesh.mesh = found->second;
                }
            });
    }

} // namespace Stratium::Editor
