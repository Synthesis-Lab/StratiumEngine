#include "StratiumEngine/Editor/Editor.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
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
        struct RuntimeMesh {
            std::string asset_id;
            Graphics::MeshHandle mesh;
            std::string texture_asset_id;
            bool alpha_blended;
        };
        std::vector<RuntimeMesh> imported_meshes;
        std::vector<
            std::pair<std::string, Graphics::TextureHandle>> imported_textures;
        const auto fail_import = [&](std::string message) {
            auto& renderer = m_engine.GetRenderer();
            for (const auto& imported : imported_meshes) {
                if (renderer.IsMeshValid(imported.mesh) &&
                    !renderer.DestroyMesh(imported.mesh)) {
                    message +=
                        " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            for (const auto& [id, texture] : imported_textures) {
                (void)id;
                if (renderer.IsTextureValid(texture) &&
                    !renderer.DestroyTexture(texture)) {
                    message +=
                        " GPU texture rollback failed: " +
                        renderer.GetLastError();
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
            [this, &renderer, &imported_meshes, &imported_textures](
                Detail::ImportedGltfMesh&& parsed_mesh,
                std::string& error) {
                Graphics::TextureHandle texture_handle;
                std::string texture_asset_id;
                if (parsed_mesh.base_color_texture) {
                    texture_asset_id =
                        parsed_mesh.base_color_texture->asset_id;
                    const auto cached =
                        m_gltf_textures.find(texture_asset_id);
                    if (cached != m_gltf_textures.end()) {
                        texture_handle = cached->second;
                    } else {
                        const auto pending = std::find_if(
                            imported_textures.begin(),
                            imported_textures.end(),
                            [&texture_asset_id](const auto& entry) {
                                return entry.first == texture_asset_id;
                            });
                        if (pending != imported_textures.end()) {
                            texture_handle = pending->second;
                        } else {
                            imported_textures.emplace_back(
                                texture_asset_id, Graphics::TextureHandle{});
                            const auto created =
                                renderer.CreateTextureFromPNG(
                                    parsed_mesh.base_color_texture->png_bytes);
                            if (!renderer.IsTextureValid(created)) {
                                imported_textures.pop_back();
                                error =
                                    "Could not upload imported glTF base-color "
                                    "texture: " +
                                    renderer.GetLastError();
                                return false;
                            }
                            imported_textures.back().second = created;
                            texture_handle = created;
                        }
                    }
                    if (!renderer.IsTextureValid(texture_handle)) {
                        error =
                            "Imported glTF base-color texture is no longer valid.";
                        return false;
                    }
                }
                imported_meshes.reserve(imported_meshes.size() + 1);
                imported_meshes.push_back({
                    std::move(parsed_mesh.asset_id), {},
                    std::move(texture_asset_id), parsed_mesh.alpha_blended});
                const auto mesh = renderer.CreateMesh(parsed_mesh.vertices);
                if (!mesh) {
                    imported_meshes.pop_back();
                    error =
                        "Could not upload imported glTF geometry: " +
                        renderer.GetLastError();
                    return false;
                }
                imported_meshes.back().mesh = mesh;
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
            for (const auto& imported : imported_meshes) {
                if (renderer.IsMeshValid(imported.mesh) &&
                    !renderer.DestroyMesh(imported.mesh)) {
                    error += " GPU rollback failed: " + renderer.GetLastError();
                }
            }
            for (const auto& [id, texture] : imported_textures) {
                (void)id;
                if (renderer.IsTextureValid(texture) &&
                    !renderer.DestroyTexture(texture)) {
                    error +=
                        " GPU texture rollback failed: " +
                        renderer.GetLastError();
                }
            }
            SetLastError(std::move(error));
            return false;
        }
        try {
            m_gltf_meshes.reserve(m_gltf_meshes.size() + imported_meshes.size());
            m_gltf_mesh_textures.reserve(
                m_gltf_mesh_textures.size() + imported_meshes.size());
            m_gltf_mesh_alpha_blending.reserve(
                m_gltf_mesh_alpha_blending.size() + imported_meshes.size());
            m_gltf_textures.reserve(
                m_gltf_textures.size() + imported_textures.size());
            for (const auto& [id, texture] : imported_textures) {
                if (!m_gltf_textures.emplace(id, texture).second) {
                    throw std::runtime_error(
                        "A glTF texture asset ID is already registered.");
                }
            }
            for (const auto& imported : imported_meshes) {
                if (!m_gltf_meshes.emplace(
                        imported.asset_id, imported.mesh).second) {
                    throw std::runtime_error(
                        "A glTF mesh asset ID is already registered.");
                }
                if (!m_gltf_mesh_alpha_blending.emplace(
                        imported.asset_id, imported.alpha_blended).second) {
                    throw std::runtime_error(
                        "A glTF mesh alpha mode is already registered.");
                }
                if (!imported.texture_asset_id.empty() &&
                    !m_gltf_mesh_textures.emplace(
                        imported.asset_id,
                        m_gltf_textures.at(imported.texture_asset_id)).second) {
                    throw std::runtime_error(
                        "A glTF mesh texture mapping is already registered.");
                }
            }
        } catch (const std::exception& exception) {
            std::string error =
                "Could not cache imported glTF meshes: " +
                std::string{exception.what()};
            for (const auto& imported : imported_meshes) {
                const auto mesh_entry =
                    m_gltf_meshes.find(imported.asset_id);
                if (mesh_entry != m_gltf_meshes.end() &&
                    mesh_entry->second.index == imported.mesh.index &&
                    mesh_entry->second.generation ==
                        imported.mesh.generation) {
                    m_gltf_meshes.erase(mesh_entry);
                    m_gltf_mesh_alpha_blending.erase(imported.asset_id);
                }
                if (!imported.texture_asset_id.empty()) {
                    const auto registered_texture =
                        m_gltf_textures.find(imported.texture_asset_id);
                    const auto texture_entry =
                        m_gltf_mesh_textures.find(imported.asset_id);
                    if (registered_texture != m_gltf_textures.end() &&
                        texture_entry != m_gltf_mesh_textures.end() &&
                        texture_entry->second == registered_texture->second) {
                        m_gltf_mesh_textures.erase(texture_entry);
                    }
                }
                if (renderer.IsMeshValid(imported.mesh) &&
                    !renderer.DestroyMesh(imported.mesh)) {
                    error += " GPU rollback failed: " +
                             renderer.GetLastError();
                }
            }
            for (const auto& [id, texture] : imported_textures) {
                const auto texture_entry = m_gltf_textures.find(id);
                if (texture_entry != m_gltf_textures.end() &&
                    texture_entry->second == texture) {
                    m_gltf_textures.erase(texture_entry);
                }
                if (renderer.IsTextureValid(texture) &&
                    !renderer.DestroyTexture(texture)) {
                    error +=
                        " GPU texture rollback failed: " +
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
        bool has_2d_renderables = false;
        world.GetRegistry().Each<Graphics::MeshRender2D>(
            [&has_2d_renderables](
                ECS::Entity, Graphics::MeshRender2D&) {
                has_2d_renderables = true;
            });
        if (has_2d_renderables) {
            SetLastError(
                "A GLB model can only be added to a 3D scene. Create or load a 3D scene first.");
            return;
        }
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
                const auto texture = m_gltf_mesh_textures.find(asset_ids[index]);
                world.GetRegistry().Emplace<Graphics::MeshRender>(
                    entity,
                    Graphics::MeshRender{
                        mesh->second, true, asset_ids[index],
                        texture == m_gltf_mesh_textures.end()
                            ? Graphics::TextureHandle{}
                            : texture->second,
                        m_gltf_mesh_alpha_blending.at(asset_ids[index])});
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
        world.set_scene_type(World::scene_type::three_dimensional);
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
                    const auto texture =
                        m_gltf_mesh_textures.find(mesh.asset_id);
                    mesh.texture = texture == m_gltf_mesh_textures.end()
                        ? Graphics::TextureHandle{}
                        : texture->second;
                    const auto alpha_blending =
                        m_gltf_mesh_alpha_blending.find(mesh.asset_id);
                    mesh.alpha_blended =
                        alpha_blending != m_gltf_mesh_alpha_blending.end() &&
                        alpha_blending->second;
                }
            });
    }

} // namespace Stratium::Editor
