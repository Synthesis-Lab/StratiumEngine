#include "StratiumEngine/Editor/Editor.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "ObjAssetParser.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Stratium::Editor {
    namespace {

        constexpr std::string_view ObjAssetPrefix = "obj://";

        bool GetObjAssetPath(
            std::string_view asset_id, std::string_view& asset_path)
        {
            if (!asset_id.starts_with(ObjAssetPrefix)) {
                return false;
            }
            const auto body = asset_id.substr(ObjAssetPrefix.size());
            const auto separator = body.find('#');
            if (separator == std::string_view::npos || separator == 0 ||
                separator + 1 >= body.size()) {
                return false;
            }
            asset_path = body.substr(0, separator);
            return true;
        }

        std::string NormalizeObjAssetPath(std::string_view path)
        {
            if (path.empty() ||
                path.find('\0') != std::string_view::npos ||
                path.find('\\') != std::string_view::npos) {
                return {};
            }
            const auto relative =
                std::filesystem::path{std::string{path}}.lexically_normal();
            if (relative.empty() || relative == "." || relative.is_absolute() ||
                relative.has_root_name()) {
                return {};
            }
            for (const auto& component : relative) {
                if (component == "..") {
                    return {};
                }
            }
            auto extension = relative.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            return extension == ".obj" ? relative.generic_string()
                                        : std::string{};
        }

    } // namespace

    void Editor::QueueObjFromAsset(
        std::string asset_path, const glm::vec3& placement_position)
    {
        const auto normalized_path = NormalizeObjAssetPath(asset_path);
        if (normalized_path.empty()) {
            SetLastError(
                "Model asset must be a Wavefront OBJ file inside the assets directory.");
            return;
        }
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before placing a 3D model.");
            return;
        }
        m_pending_obj_asset_path = normalized_path;
        m_pending_obj_position = placement_position;
        PushOutput(
            "Queued OBJ model import from " + m_pending_obj_asset_path + ".");
    }

    bool Editor::LoadObjAsset(std::string_view requested_asset_path)
    {
        const auto asset_path = NormalizeObjAssetPath(requested_asset_path);
        if (asset_path.empty()) {
            SetLastError("OBJ model path must be a project-relative .obj asset.");
            return false;
        }
        if (std::find(
                m_loaded_obj_assets.begin(), m_loaded_obj_assets.end(),
                asset_path) != m_loaded_obj_assets.end()) {
            return true;
        }

        auto& assets = m_engine.GetAssets();
        const auto asset = assets.Load(asset_path);
        if (!asset) {
            SetLastError(
                "Could not load OBJ asset '" + asset_path + "': " +
                assets.GetLastError());
            return false;
        }
        const auto* asset_data = assets.Get(asset);
        if (!asset_data) {
            const bool unloaded = assets.Unload(asset);
            SetLastError(
                "Loaded OBJ asset could not be accessed." +
                (unloaded
                     ? std::string{}
                     : " Asset cleanup failed: " + assets.GetLastError()));
            return false;
        }

        struct RuntimeMesh {
            std::string asset_id;
            Graphics::MeshHandle mesh;
            bool alpha_blended;
        };
        std::vector<RuntimeMesh> imported_meshes;
        auto& renderer = m_engine.GetRenderer();
        const auto fail_import = [&](std::string message) {
            for (const auto& imported : imported_meshes) {
                if (renderer.IsMeshValid(imported.mesh) &&
                    !renderer.DestroyMesh(imported.mesh)) {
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

        const auto load_material_library =
            [&assets](
                std::string_view material_path,
                std::vector<std::byte>& material_bytes,
                std::string& error) {
                const auto material_asset = assets.Load(material_path);
                if (!material_asset) {
                    error =
                        "Could not load OBJ material library '" +
                        std::string{material_path} + "': " +
                        assets.GetLastError();
                    return false;
                }
                const auto* material_data = assets.Get(material_asset);
                if (!material_data) {
                    error =
                        "Loaded OBJ material library could not be accessed.";
                    if (!assets.Unload(material_asset)) {
                        error +=
                            " Asset cleanup failed: " + assets.GetLastError();
                    }
                    return false;
                }
                const auto& source_bytes = material_data->GetBytes();
                material_bytes.assign(
                    source_bytes.begin(), source_bytes.end());
                if (!assets.Unload(material_asset)) {
                    error =
                        "Could not release OBJ material library: " +
                        assets.GetLastError();
                    return false;
                }
                return true;
            };
        const auto upload_mesh =
            [&renderer, &imported_meshes](
                Detail::ImportedObjMesh&& parsed_mesh,
                std::string& error) {
                imported_meshes.reserve(imported_meshes.size() + 1);
                imported_meshes.push_back({
                    std::move(parsed_mesh.asset_id), {},
                    parsed_mesh.alpha_blended});
                const auto mesh = renderer.CreateMesh(parsed_mesh.vertices);
                if (!mesh) {
                    imported_meshes.pop_back();
                    error =
                        "Could not upload imported OBJ geometry: " +
                        renderer.GetLastError();
                    return false;
                }
                imported_meshes.back().mesh = mesh;
                return true;
            };

        std::string parse_error;
        if (!Detail::ParseObjMeshes(
                asset_path, asset_data->GetBytes(), load_material_library,
                upload_mesh, parse_error)) {
            return fail_import(std::move(parse_error));
        }
        const auto mesh_count = imported_meshes.size();
        if (!assets.Unload(asset)) {
            std::string error =
                "Could not release imported OBJ data: " + assets.GetLastError();
            for (const auto& imported : imported_meshes) {
                if (renderer.IsMeshValid(imported.mesh) &&
                    !renderer.DestroyMesh(imported.mesh)) {
                    error += " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            SetLastError(std::move(error));
            return false;
        }

        std::vector<std::string> registered_ids;
        try {
            m_obj_meshes.reserve(m_obj_meshes.size() + imported_meshes.size());
            m_obj_mesh_alpha_blending.reserve(
                m_obj_mesh_alpha_blending.size() + imported_meshes.size());
            m_loaded_obj_assets.reserve(m_loaded_obj_assets.size() + 1);
            registered_ids.reserve(imported_meshes.size());
            for (const auto& imported : imported_meshes) {
                if (!m_obj_meshes.emplace(
                        imported.asset_id, imported.mesh).second) {
                    throw std::runtime_error(
                        "An OBJ mesh asset ID is already registered.");
                }
                registered_ids.push_back(imported.asset_id);
                if (!m_obj_mesh_alpha_blending.emplace(
                        imported.asset_id, imported.alpha_blended).second) {
                    throw std::runtime_error(
                        "An OBJ mesh alpha mode is already registered.");
                }
            }
            m_loaded_obj_assets.push_back(asset_path);
        } catch (const std::exception& exception) {
            std::string error =
                "Could not cache imported OBJ meshes: " +
                std::string{exception.what()};
            for (const auto& asset_id : registered_ids) {
                m_obj_meshes.erase(asset_id);
                m_obj_mesh_alpha_blending.erase(asset_id);
            }
            for (const auto& imported : imported_meshes) {
                if (renderer.IsMeshValid(imported.mesh) &&
                    !renderer.DestroyMesh(imported.mesh)) {
                    error += " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            SetLastError(std::move(error));
            return false;
        }

        PushOutput(
            "Imported " + asset_path + " (" + std::to_string(mesh_count) +
            " static OBJ material part(s)).");
        return true;
    }

    void Editor::CreateEntitiesFromObjAsset(
        std::string_view asset_path, const glm::vec3& placement_position)
    {
        const auto normalized_path = NormalizeObjAssetPath(asset_path);
        if (normalized_path.empty()) {
            SetLastError("OBJ model path must be a project-relative .obj asset.");
            return;
        }
        const auto asset_prefix =
            std::string{ObjAssetPrefix} + normalized_path + "#";
        std::vector<std::string> asset_ids;
        for (const auto& [asset_id, mesh] : m_obj_meshes) {
            (void)mesh;
            if (asset_id.starts_with(asset_prefix)) {
                asset_ids.push_back(asset_id);
            }
        }
        std::sort(asset_ids.begin(), asset_ids.end());
        if (asset_ids.empty()) {
            SetLastError("Imported OBJ contains no renderable triangle parts.");
            return;
        }

        auto& world = m_engine.GetWorld();
        bool has_2d_renderables = false;
        world.GetRegistry().Each<Graphics::MeshRender2D>(
            [&has_2d_renderables](
                ECS::Entity, Graphics::MeshRender2D&) {
                has_2d_renderables = true;
            });
        if (has_2d_renderables) {
            SetLastError(
                "An OBJ model can only be added to a 3D scene. Create or load a 3D scene first.");
            return;
        }
        std::vector<ECS::Entity> created_entities;
        try {
            for (std::size_t index = 0; index < asset_ids.size(); ++index) {
                const auto mesh = m_obj_meshes.find(asset_ids[index]);
                if (mesh == m_obj_meshes.end() ||
                    !m_engine.GetRenderer().IsMeshValid(mesh->second)) {
                    throw std::runtime_error(
                        "Imported OBJ GPU mesh is no longer valid.");
                }
                const auto entity = world.CreateEntity(
                    std::filesystem::path{normalized_path}.filename().string() +
                    " Part " + std::to_string(index + 1));
                created_entities.push_back(entity);
                world.AddTransform(entity).SetLocalPosition(placement_position);
                world.GetRegistry().Emplace<Graphics::MeshRender>(
                    entity,
                    Graphics::MeshRender{
                        mesh->second, true, asset_ids[index], {},
                        m_obj_mesh_alpha_blending.at(asset_ids[index])});
            }
        } catch (const std::exception& exception) {
            for (auto iterator = created_entities.rbegin();
                 iterator != created_entities.rend(); ++iterator) {
                if (!world.DestroyEntity(*iterator)) {
                    SetLastError(
                        "Could not roll back an incomplete OBJ import: " +
                        world.GetLastError());
                }
            }
            SetLastError(
                "Could not add OBJ model to the scene: " +
                std::string{exception.what()});
            return;
        }
        world.set_scene_type(World::scene_type::three_dimensional);
        m_selected_entity = created_entities.back();
        m_scene_mode = SceneMode::ThreeD;
        MarkSceneChanged();
        PushOutput(
            "Added " + std::to_string(created_entities.size()) +
            " OBJ model part(s) from " + normalized_path + ".");
    }

    void Editor::ResolveObjMeshes()
    {
        m_obj_resolution_pending = false;
        auto& registry = m_engine.GetWorld().GetRegistry();
        registry.Each<Transform, Graphics::MeshRender>(
            [this](ECS::Entity, Transform&, Graphics::MeshRender& mesh) {
                std::string_view asset_path;
                if (!GetObjAssetPath(mesh.asset_id, asset_path) ||
                    !LoadObjAsset(asset_path)) {
                    return;
                }
                const auto found = m_obj_meshes.find(mesh.asset_id);
                if (found != m_obj_meshes.end()) {
                    mesh.mesh = found->second;
                    const auto alpha_blending =
                        m_obj_mesh_alpha_blending.find(mesh.asset_id);
                    mesh.alpha_blended =
                        alpha_blending != m_obj_mesh_alpha_blending.end() &&
                        alpha_blending->second;
                }
            });
    }

} // namespace Stratium::Editor
