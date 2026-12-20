#include "StratiumEngine/Editor/Editor.hpp"

#include "StratiumEngine/Core/SceneSerializer.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/OrthographicCamera.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"
#include "StratiumEngine/Graphics/ImageDecoder.hpp"
#include "EditorHistory.hpp"
#include "EditorAssetCatalog.hpp"
#include "EditorConfig.hpp"
#include "EditorFontValidation.hpp"
#include "EditorPalette.hpp"
#include "SpriteSheetMetadata.hpp"
#include "LuaTemplateMigration.hpp"
#include "GltfAssetParser.hpp"
#include "ObjAssetParser.hpp"
#include "ViewportMath.hpp"

#include "imgui.h"
#include "imgui_internal.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_process.h>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/quaternion.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cfloat>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <system_error>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace Stratium::Editor {
    namespace {

        constexpr std::string_view Builtin2DQuadAssetId =
            "stratium://primitives/quad-2d";
        constexpr std::string_view Builtin3DCubeAssetId =
            "stratium://primitives/cube-3d";
        constexpr std::string_view GltfAssetPrefix = "gltf://";
        constexpr std::uint64_t TransformGizmoInteractionId =
            0xFFFFFFFFFFFFFFFFULL;
        constexpr std::size_t MaximumGltfAssetBytes = 256u * 1024u * 1024u;
        constexpr std::size_t MaximumGltfPrimitiveVertices = 5u * 1024u * 1024u;
        constexpr std::uintmax_t MaximumEditorFontBytes = 32u * 1024u * 1024u;
        constexpr std::uintmax_t MaximumScriptMigrationBytes =
            1024u * 1024u;
        constexpr float EditorFontSizePixels = 16.0f;

        struct MSAASampleOption {
            SDL_GPUSampleCount sample_count;
            std::uint32_t value;
            const char* label;
        };

        constexpr std::array<MSAASampleOption, 4> MSAASampleOptions{{
            {SDL_GPU_SAMPLECOUNT_1, 1, "1x (Off)"},
            {SDL_GPU_SAMPLECOUNT_2, 2, "2x"},
            {SDL_GPU_SAMPLECOUNT_4, 4, "4x"},
            {SDL_GPU_SAMPLECOUNT_8, 8, "8x (Max)"}
        }};

        const MSAASampleOption* FindMSAAOption(std::uint32_t value)
        {
            const auto found = std::find_if(
                MSAASampleOptions.begin(), MSAASampleOptions.end(),
                [value](const MSAASampleOption& option) {
                    return option.value == value;
                });
            return found == MSAASampleOptions.end() ? nullptr : &*found;
        }

        const MSAASampleOption* FindMSAAOption(SDL_GPUSampleCount sample_count)
        {
            const auto found = std::find_if(
                MSAASampleOptions.begin(), MSAASampleOptions.end(),
                [sample_count](const MSAASampleOption& option) {
                    return option.sample_count == sample_count;
                });
            return found == MSAASampleOptions.end() ? nullptr : &*found;
        }

        bool IsImageExtension(std::string_view extension)
        {
            return extension == ".png" || extension == ".jpg" ||
                   extension == ".jpeg" || extension == ".ktx2";
        }

        Graphics::ImageAssetFormat GetImageFormat(std::string_view extension)
        {
            if (extension == ".jpg" || extension == ".jpeg") {
                return Graphics::ImageAssetFormat::JPEG;
            }
            if (extension == ".ktx2") {
                return Graphics::ImageAssetFormat::KTX2;
            }
            return Graphics::ImageAssetFormat::PNG;
        }

        ImVec4 ToImGuiColor(Detail::SrgbColor color)
        {
            return {
                Detail::SrgbChannelToUnit(color.red),
                Detail::SrgbChannelToUnit(color.green),
                Detail::SrgbChannelToUnit(color.blue),
                Detail::SrgbChannelToUnit(color.alpha)};
        }

        constexpr ImU32 ToImGuiColorU32(Detail::SrgbColor color)
        {
            return IM_COL32(color.red, color.green, color.blue, color.alpha);
        }

        glm::vec4 ToRendererColor(Detail::SrgbColor color)
        {
            // The editor requests SDL's SDR UNORM swapchain, which stores sRGB code values directly.
            return {
                Detail::SrgbChannelToUnit(color.red),
                Detail::SrgbChannelToUnit(color.green),
                Detail::SrgbChannelToUnit(color.blue),
                Detail::SrgbChannelToUnit(color.alpha)};
        }

        std::string MakeGltfMeshAssetId(
            std::string_view asset_path, std::size_t node_index,
            std::size_t primitive_index)
        {
            return std::string{GltfAssetPrefix} + std::string{asset_path} + "#" +
                   std::to_string(node_index) + "/" +
                   std::to_string(primitive_index);
        }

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

        struct BuiltinMeshAsset {
            std::string_view id;
            std::string_view name;
            Editor::SceneMode mode;
        };

        constexpr std::array<BuiltinMeshAsset, 2> BuiltinMeshAssets{{
            {Builtin2DQuadAssetId, "2D Quad", Editor::SceneMode::TwoD},
            {Builtin3DCubeAssetId, "3D Cube", Editor::SceneMode::ThreeD}
        }};

        float DistanceToSegment(
            const glm::vec2& point, const glm::vec2& start,
            const glm::vec2& end)
        {
            const glm::vec2 segment = end - start;
            const float length_squared = glm::dot(segment, segment);
            const float projected_fraction = length_squared > 0.0f
                ? std::clamp(glm::dot(point - start, segment) / length_squared,
                             0.0f, 1.0f)
                : 0.0f;
            return glm::length(point - (start + segment * projected_fraction));
        }

        glm::vec3 NormalizeOr(
            const glm::vec3& value, const glm::vec3& fallback)
        {
            const float length_squared = glm::dot(value, value);
            return std::isfinite(length_squared) && length_squared > 1.0e-8f
                ? value / std::sqrt(length_squared)
                : fallback;
        }

        bool IsPathInside(
            const std::filesystem::path& root,
            const std::filesystem::path& candidate,
            bool allow_root = false)
        {
            if (candidate == root) {
                return allow_root;
            }
            const auto relative = candidate.lexically_relative(root);
            if (relative.empty() || relative.is_absolute()) {
                return false;
            }
            const auto first = relative.begin();
            return first != relative.end() && *first != "..";
        }

        std::vector<Graphics::Vertex3D> MakeCubeVertices()
        {
            std::vector<Graphics::Vertex3D> vertices;
            vertices.reserve(36);
            const auto add_face = [&vertices](
                                      const glm::vec3& a,
                                      const glm::vec3& b,
                                      const glm::vec3& c,
                                      const glm::vec3& d,
                                      const glm::vec3& color) {
                vertices.push_back({a, color});
                vertices.push_back({b, color});
                vertices.push_back({c, color});
                vertices.push_back({a, color});
                vertices.push_back({c, color});
                vertices.push_back({d, color});
            };
            const glm::vec3 p000{-0.75f, -0.75f, -0.75f};
            const glm::vec3 p001{-0.75f, -0.75f, 0.75f};
            const glm::vec3 p010{-0.75f, 0.75f, -0.75f};
            const glm::vec3 p011{-0.75f, 0.75f, 0.75f};
            const glm::vec3 p100{0.75f, -0.75f, -0.75f};
            const glm::vec3 p101{0.75f, -0.75f, 0.75f};
            const glm::vec3 p110{0.75f, 0.75f, -0.75f};
            const glm::vec3 p111{0.75f, 0.75f, 0.75f};
            add_face(p001, p101, p111, p011, {0.32f, 0.70f, 0.92f});
            add_face(p100, p000, p010, p110, {0.35f, 0.55f, 0.84f});
            add_face(p000, p001, p011, p010, {0.35f, 0.82f, 0.70f});
            add_face(p101, p100, p110, p111, {0.28f, 0.65f, 0.57f});
            add_face(p010, p011, p111, p110, {0.78f, 0.70f, 0.40f});
            add_face(p000, p100, p101, p001, {0.76f, 0.52f, 0.35f});
            return vertices;
        }

    } // namespace

    Editor::Editor(
        Engine& engine, std::filesystem::path preferences_directory,
        std::filesystem::path project_root, std::string project_display_name,
        ImFont* mono_editor_font)
        : m_engine(engine),
          m_preferences_directory(std::move(preferences_directory)),
          m_project_root(project_root.empty()
                             ? std::filesystem::path{STRATIUM_PROJECT_ROOT}
                             : std::move(project_root)),
          m_asset_root(m_project_root / "assets"),
          m_asset_directory(m_project_root),
          m_project_display_name(std::move(project_display_name)),
          m_mono_editor_font(mono_editor_font),
          m_asset_catalog(std::make_unique<Detail::EditorAssetCatalog>()),
          m_history(std::make_unique<Detail::EditorHistory>())
    {
        constexpr char default_scene[] = "scenes/main.stratium";
        std::copy(std::begin(default_scene), std::end(default_scene), m_scene_path.begin());
        constexpr char default_lua[] =
            "local Stratium = require(\"stratium\")\n"
            "local entity = Stratium.Entity.create(\"Console entity\")\n"
            "Stratium.Transform.set_position(\n"
            "    entity, Stratium.Math.vec3(0, 0, 0))";
        std::copy(std::begin(default_lua), std::end(default_lua), m_lua_source.begin());
    }

    Editor::~Editor()
    {
        ReleaseCustomEditorFont();
        m_script_engine.StopScripts();
        StopAudioPreview();
        auto& renderer = m_engine.GetRenderer();
        if (!renderer.IsInitialized()) {
            return;
        }
        for (const auto& [asset_path, texture] : m_sprite_textures) {
            (void)asset_path;
            if (renderer.IsTextureValid(texture) &&
                !renderer.DestroyTexture(texture)) {
                SetLastError(
                    "Could not release sprite texture: " + renderer.GetLastError());
            }
        }
        for (const auto& [asset_id, mesh] : m_gltf_meshes) {
            (void)asset_id;
            if (renderer.IsMeshValid(mesh) && !renderer.DestroyMesh(mesh)) {
                SetLastError(
                    "Could not release imported glTF mesh: " +
                    renderer.GetLastError());
            }
        }
        for (const auto& [asset_id, mesh] : m_obj_meshes) {
            (void)asset_id;
            if (renderer.IsMeshValid(mesh) && !renderer.DestroyMesh(mesh)) {
                SetLastError(
                    "Could not release imported OBJ mesh: " +
                    renderer.GetLastError());
            }
        }
        for (const auto& [asset_id, texture] : m_gltf_textures) {
            (void)asset_id;
            if (renderer.IsTextureValid(texture) &&
                !renderer.DestroyTexture(texture)) {
                SetLastError(
                    "Could not release imported glTF texture: " +
                    renderer.GetLastError());
            }
        }
    }

    void Editor::Shutdown()
    {
        ReleaseCustomEditorFont();
        m_script_engine.StopScripts();
        StopAudioPreview();
        m_play_session_active = false;
    }

    bool Editor::InitializeScriptEngine()
    {
        Scripting::ScriptServices services;
        services.input = &m_engine.GetInput();
        services.assets = &m_engine.GetAssets();
        services.audio = &m_engine.GetAudio();
        services.graphics = &m_engine.GetRenderer();
        services.physics = &m_engine.GetPhysics();
        services.physics_2d = &m_engine.GetPhysics2D();
        return m_script_engine.Initialize(m_engine.GetWorld(), services);
    }

    bool Editor::Initialize()
    {
        std::error_code filesystem_error;
        std::filesystem::create_directories(m_preferences_directory, filesystem_error);
        if (filesystem_error) {
            SetLastError("Could not create editor preferences directory: " +
                         filesystem_error.message());
            return false;
        }

        std::filesystem::create_directories(m_asset_root, filesystem_error);
        if (filesystem_error) {
            SetLastError(
                "Could not create project assets directory: " +
                filesystem_error.message());
            return false;
        }
        std::string file_system_error;
        if (!m_file_system.initialize(m_project_root, file_system_error)) {
            SetLastError(
                "Could not initialize project File System: " +
                file_system_error);
            return false;
        }

        auto& assets = m_engine.GetAssets();
        if (!assets.IsInitialized()) {
            if (!assets.Initialize({m_asset_root})) {
                SetLastError(
                    "Could not initialize project assets: " +
                    assets.GetLastError());
                return false;
            }
        } else {
            const auto configured_root = std::filesystem::weakly_canonical(
                assets.GetRootDirectory(), filesystem_error);
            std::error_code expected_root_error;
            const auto expected_root = std::filesystem::weakly_canonical(
                m_asset_root, expected_root_error);
            if (filesystem_error || expected_root_error ||
                configured_root != expected_root) {
                SetLastError(
                    "The engine AssetManager is initialized with a different "
                    "or inaccessible project asset root.");
                return false;
            }
        }

        if (!LoadProjectSettings()) {
            return false;
        }
        LoadMSAAPreference();
        std::string font_error;
        if (!InitializeEditorFont(font_error)) {
            SetLastError("Could not initialize Editor font: " + font_error);
            return false;
        }
        if (!font_error.empty()) {
            m_font_asset_error = std::move(font_error);
            PushOutput("Editor font: " + m_font_asset_error);
        }
        RefreshAssetCatalog();

        if (!ensure_builtin_meshes()) {
            return false;
        }

        m_layout_initialized =
            std::filesystem::exists(
                m_preferences_directory / "layout-v5.ini",
                filesystem_error);
        if (filesystem_error) {
            SetLastError("Could not inspect editor layout preferences: " +
                         filesystem_error.message());
        }
        initialize_theme();
        MigrateGeneratedLuaTemplates();
        std::string vscode_error;
        if (!ConfigureVisualStudioCodeIntegration(vscode_error)) {
            PushOutput(
                "Visual Studio Code integration: " + vscode_error);
        }
        m_lua_available = InitializeScriptEngine();
        if (!m_lua_available) {
            SetLastError("Could not initialize Lua tools: " +
                         m_script_engine.GetLastError());
        }
        std::error_code scene_error;
        std::filesystem::path scene_path;
        std::string scene_relative_path;
        if (!ResolveScenePath(
                m_scene_path.data(), scene_path, scene_relative_path)) {
            SetLastError("Project startup scene path is invalid.");
            return false;
        }
        if (std::filesystem::exists(scene_path, scene_error)) {
            if (scene_error) {
                SetLastError("Could not inspect startup scene: " +
                             scene_error.message());
            } else {
                LoadScene(scene_relative_path);
            }
        } else if (scene_error) {
            SetLastError("Could not inspect startup scene: " +
                         scene_error.message());
        }
        ProcessPendingResources();
        ResetHistory(true);
        return true;
    }

    void Editor::ProcessPendingResources()
    {
        if (m_play_session_active) {
            if (!m_script_engine.ReloadChangedScripts()) {
                ReportLuaScriptErrors();
            } else if (m_last_error.starts_with("Lua hot reload failed: ")) {
                m_last_error.clear();
            }
        }
        if (m_gltf_resolution_pending) {
            ResolveGltfMeshes();
        }
        if (m_obj_resolution_pending) {
            ResolveObjMeshes();
        }
        if (m_sprite_resolution_pending) {
            m_sprite_resolution_pending = false;
            ResolveSpriteTextures();
        }
        if (!m_pending_gltf_asset_path.empty()) {
            auto asset_path = std::move(m_pending_gltf_asset_path);
            m_pending_gltf_asset_path.clear();
            if (LoadGltfAsset(asset_path)) {
                CreateEntitiesFromGltfAsset(
                    asset_path, m_pending_gltf_position);
            }
        }
        if (!m_pending_obj_asset_path.empty()) {
            auto asset_path = std::move(m_pending_obj_asset_path);
            m_pending_obj_asset_path.clear();
            if (LoadObjAsset(asset_path)) {
                CreateEntitiesFromObjAsset(
                    asset_path, m_pending_obj_position);
            }
        }
        if (m_editor_font_change_pending) {
            m_editor_font_change_pending = false;
            auto asset_path = std::move(m_pending_editor_font_asset);
            m_pending_editor_font_asset.clear();
            if (asset_path.empty()) {
                ResetEditorFont();
            } else {
                SetEditorFont(asset_path);
            }
        }
        if (m_pending_sprite_asset_path.empty()) {
            return;
        }

        auto asset_path = std::move(m_pending_sprite_asset_path);
        m_pending_sprite_asset_path.clear();
        const auto texture = LoadSpriteTexture(asset_path);
        if (!m_engine.GetRenderer().IsTextureValid(texture)) {
            return;
        }

        const auto previously_selected = m_selected_entity;
        Graphics::SpriteSheet sprite_sheet;
        bool has_sprite_sheet = false;
        std::string sprite_sheet_error;
        if (!LoadSpriteSheet(
                asset_path, sprite_sheet, has_sprite_sheet,
                sprite_sheet_error)) {
            SetLastError(sprite_sheet_error);
            return;
        }
        CreatePrimitive(SceneMode::TwoD, &m_pending_sprite_position, false);
        if (m_selected_entity == previously_selected ||
            !m_engine.GetWorld().IsAlive(m_selected_entity)) {
            return;
        }
        auto* renderable = m_engine.GetWorld().GetRegistry()
                              .TryGet<Graphics::MeshRender2D>(m_selected_entity);
        if (!renderable) {
            SetLastError("Could not create the sprite's 2D render component.");
            return;
        }
        renderable->texture = texture;
        renderable->texture_asset_id = std::move(asset_path);
        renderable->tint = glm::vec4{1.0f};
        if (has_sprite_sheet) {
            auto& registry = m_engine.GetWorld().GetRegistry();
            if (registry.Has<Graphics::SpriteSheet>(m_selected_entity)) {
                registry.Remove<Graphics::SpriteSheet>(m_selected_entity);
            }
            registry.Emplace<Graphics::SpriteSheet>(
                m_selected_entity, std::move(sprite_sheet));
        }
        MarkSceneChanged();
        PushOutput("Created sprite from " + renderable->texture_asset_id + ".");
    }

    void Editor::FixedUpdateScripts(float delta_seconds)
    {
        if (m_play_session_active && m_lua_available) {
            m_script_engine.FixedUpdate(delta_seconds);
            ReportLuaScriptErrors();
            const auto& script_error = m_script_engine.GetLastError();
            constexpr std::string_view PhysicsOverflowError =
                "Physics contact event queue overflowed";
            if (script_error.starts_with(PhysicsOverflowError) &&
                script_error != m_last_reported_script_error) {
                m_last_reported_script_error = script_error;
                SetLastError("Lua runtime error: " + script_error);
            }
        }
    }

    void Editor::UpdateScripts(float delta_seconds)
    {
        if (m_play_session_active && m_lua_available) {
            m_script_engine.Update(delta_seconds);
            ReportLuaScriptErrors();
        }
    }

    void Editor::Draw()
    {
        UpdateUIScaleAnimation();
        DrawMenuBar();
        CanRenderScene();
        const ImGuiViewport* main_viewport = ImGui::GetMainViewport();
        constexpr ImGuiDockNodeFlags dock_flags = ImGuiDockNodeFlags_PassthruCentralNode;
        ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.0f, 0.0f, 0.0f, 0.0f});
        const ImGuiID dockspace_id =
            ImGui::DockSpaceOverViewport(0, main_viewport, dock_flags);
        ImGui::PopStyleColor();

        if (!m_layout_initialized) {
            ImGui::DockBuilderRemoveNode(dockspace_id);
            ImGui::DockBuilderAddNode(
                dockspace_id, ImGuiDockNodeFlags_DockSpace | dock_flags);
            ImGui::DockBuilderSetNodeSize(dockspace_id, main_viewport->Size);
            ImGuiID center = dockspace_id;
            const ImGuiID left = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Left, 0.19f, nullptr, &center);
            const ImGuiID right = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Right, 0.23f, nullptr, &center);
            const ImGuiID bottom = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Down, 0.22f, nullptr, &center);
            const ImGuiID top = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Up, 0.12f, nullptr, &center);
            ImGuiID assets = bottom;
            const ImGuiID diagnostics = ImGui::DockBuilderSplitNode(
                assets, ImGuiDir_Right, 0.42f, nullptr, &assets);
            ImGui::DockBuilderDockWindow("Hierarchy", left);
            ImGui::DockBuilderDockWindow("Inspector", right);
            ImGui::DockBuilderDockWindow("File System", assets);
            ImGui::DockBuilderDockWindow("Asset Inspector", right);
            ImGui::DockBuilderDockWindow("Audio", diagnostics);
            ImGui::DockBuilderDockWindow("Debugger", diagnostics);
            ImGui::DockBuilderDockWindow("Lua", diagnostics);
            ImGui::DockBuilderDockWindow("Toolbar", top);
            ImGui::DockBuilderDockWindow("Scene", center);
            ImGui::DockBuilderDockWindow("Game", center);
            ImGui::DockBuilderFinish(dockspace_id);
            m_layout_initialized = true;
        }

        DrawToolbar();
        DrawHierarchy();
        DrawInspector();
        DrawFileSystem();
        DrawAudio();
        DrawLuaConsole();
        DrawDebugger();
        m_game_view_active = false;
        DrawSceneView();
        DrawGameView();

        if (m_scene_viewport.width > 0.0f && m_scene_viewport.height > 0.0f) {
            std::uint32_t drawable_width = 0;
            std::uint32_t drawable_height = 0;
            if (m_engine.GetRenderer().GetDrawableSize(drawable_width, drawable_height) &&
                main_viewport->Size.x > 0.0f && main_viewport->Size.y > 0.0f) {
                const float scale_x =
                    static_cast<float>(drawable_width) / main_viewport->Size.x;
                const float scale_y =
                    static_cast<float>(drawable_height) / main_viewport->Size.y;
                m_scene_viewport.x =
                    (m_scene_viewport.x - main_viewport->Pos.x) * scale_x;
                m_scene_viewport.y =
                    (m_scene_viewport.y - main_viewport->Pos.y) * scale_y;
                m_scene_viewport.width *= scale_x;
                m_scene_viewport.height *= scale_y;
                if (m_scene_viewport.x >= 0.0f && m_scene_viewport.y >= 0.0f &&
                    m_scene_viewport.x + m_scene_viewport.width <= drawable_width &&
                    m_scene_viewport.y + m_scene_viewport.height <= drawable_height) {
                    if (m_scene_viewport.width < 1.0f || m_scene_viewport.height < 1.0f) {
                        m_scene_viewport = {};
                    }
                } else {
                    m_scene_viewport = {};
                }
            } else {
                m_scene_viewport = {};
            }
        }

        if (m_scene_viewport.width > 0.0f && m_scene_viewport.height > 0.0f) {
            const auto width = static_cast<std::uint32_t>(m_scene_viewport.width);
            const auto height = static_cast<std::uint32_t>(m_scene_viewport.height);
            if (m_game_view_active) {
                bool camera_found = false;
                auto& world = m_engine.GetWorld();
                world.GetRegistry().Each<
                    Transform, Graphics::camera_component>(
                    [&](ECS::Entity, Transform& transform,
                        Graphics::camera_component& camera) {
                        if (camera_found || !camera.primary) {
                            return;
                        }
                        const glm::mat4 world_transform =
                            transform.GetWorldMatrix();
                        const glm::vec3 camera_position{
                            world_transform[3]};
                        m_game_camera_position = camera_position;
                        if (m_scene_mode == SceneMode::TwoD) {
                            Graphics::OrthographicCamera projection;
                            const float half_height =
                                camera.orthographic_height * 0.5f;
                            const float half_width = half_height *
                                static_cast<float>(width) /
                                static_cast<float>(height);
                            projection.left = -half_width;
                            projection.right = half_width;
                            projection.top = -half_height;
                            projection.bottom = half_height;
                            projection.position = camera_position;
                            camera_found = projection.BuildViewProjection(
                                width, height, m_view_projection);
                        } else {
                            const float aspect =
                                static_cast<float>(width) /
                                static_cast<float>(height);
                            const glm::mat4 view =
                                glm::inverse(world_transform);
                            const glm::mat4 projection =
                                glm::perspectiveRH_ZO(
                                    camera.vertical_fov_radians,
                                    aspect,
                                    camera.near_plane,
                                    camera.far_plane);
                            m_view_projection = projection * view;
                            camera_found = true;
                        }
                    });
                if (!camera_found) {
                    m_scene_viewport = {};
                    SetLastError(
                        "Game view requires an enabled primary scene camera.");
                }
            } else if (m_scene_mode == SceneMode::TwoD) {
                Graphics::OrthographicCamera camera;
                camera.left = -640.0f * m_2d_zoom;
                camera.right = 640.0f * m_2d_zoom;
                camera.top = -360.0f * m_2d_zoom;
                camera.bottom = 360.0f * m_2d_zoom;
                camera.position = {
                    m_2d_camera_position.x, m_2d_camera_position.y, 0.0f};
                if (!camera.BuildViewProjection(width, height, m_view_projection)) {
                    m_scene_viewport = {};
                }
            } else {
                const float cos_pitch = std::cos(m_3d_pitch);
                const glm::vec3 camera_position = m_3d_camera_target +
                    glm::vec3{
                        cos_pitch * std::sin(m_3d_yaw),
                        std::sin(m_3d_pitch),
                        cos_pitch * std::cos(m_3d_yaw)} * m_3d_distance;
                const glm::mat4 view = glm::lookAtRH(
                    camera_position, m_3d_camera_target, {0.0f, 1.0f, 0.0f});
                const float aspect =
                    static_cast<float>(width) / static_cast<float>(height);
                const glm::mat4 projection = glm::perspectiveRH_ZO(
                    glm::radians(48.0f), aspect, 0.1f, 1000.0f);
                m_view_projection = projection * view;
            }
        }
        FinishHistoryInteraction();
    }

    void Editor::DrawMenuBar()
    {
        const bool keyboard_command_allowed =
            !ImGui::GetIO().WantTextInput && ImGui::GetActiveID() == 0;
        if (keyboard_command_allowed && ImGui::GetIO().KeyCtrl &&
            ImGui::IsKeyPressed(ImGuiKey_Z)) {
            RestoreHistoryState(ImGui::GetIO().KeyShift);
        } else if (keyboard_command_allowed && ImGui::GetIO().KeyCtrl &&
                   ImGui::IsKeyPressed(ImGuiKey_Y)) {
            RestoreHistoryState(true);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_S) && ImGui::GetIO().KeyCtrl &&
            !ImGui::GetIO().WantTextInput) {
            SaveScene();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_O) && ImGui::GetIO().KeyCtrl &&
            !ImGui::GetIO().WantTextInput) {
            RequestLoadScene();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F) && !ImGui::GetIO().WantTextInput &&
            ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)) {
            FrameSelection();
        }
        if (!ImGui::GetIO().WantTextInput &&
            ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)) {
            if (ImGui::IsKeyPressed(ImGuiKey_W)) {
                m_transform_tool = TransformTool::Translate;
            } else if (ImGui::IsKeyPressed(ImGuiKey_E)) {
                m_transform_tool = TransformTool::Rotate;
            } else if (ImGui::IsKeyPressed(ImGuiKey_R)) {
                m_transform_tool = TransformTool::Scale;
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_D) && ImGui::GetIO().KeyCtrl &&
            !ImGui::GetIO().WantTextInput) {
            DuplicateSelectedEntity();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) &&
            !ImGui::GetIO().WantTextInput && m_engine.IsPaused() &&
            m_engine.GetWorld().IsAlive(m_selected_entity)) {
            m_entity_to_delete = m_selected_entity;
        }
        if (!ImGui::BeginMainMenuBar()) {
            return;
        }
        if (ImGui::BeginMenu("File")) {
            const bool can_edit_scene =
                m_engine.IsPaused() && !m_play_session_active;
            if (ImGui::MenuItem("New Scene", nullptr, false, can_edit_scene)) {
                m_show_new_scene_confirmation = true;
                m_open_new_scene_popup_pending = true;
            }
            if (ImGui::MenuItem("Save Scene", "Ctrl+S", false, can_edit_scene)) {
                SaveScene();
            }
            if (ImGui::MenuItem("Load Scene", "Ctrl+O", false, can_edit_scene)) {
                RequestLoadScene();
            }
            if (ImGui::MenuItem("Duplicate Entity", "Ctrl+D", false,
                                m_engine.IsPaused() &&
                                    m_engine.GetWorld().IsAlive(m_selected_entity))) {
                DuplicateSelectedEntity();
            }
            if (ImGui::MenuItem("Delete Entity", "Delete", false,
                                m_engine.IsPaused() &&
                                    m_engine.GetWorld().IsAlive(m_selected_entity))) {
                m_entity_to_delete = m_selected_entity;
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            const bool can_edit_history =
                m_engine.IsPaused() && !m_play_session_active &&
                CanUseHistory();
            ImGui::BeginDisabled(!can_edit_history || !m_history->CanUndo());
            if (ImGui::MenuItem("Undo", "Ctrl+Z")) {
                RestoreHistoryState(false);
            }
            ImGui::EndDisabled();
            ImGui::BeginDisabled(!can_edit_history || !m_history->CanRedo());
            if (ImGui::MenuItem("Redo", "Ctrl+Y")) {
                RestoreHistoryState(true);
            }
            ImGui::EndDisabled();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            if (ImGui::BeginMenu("Scene Anti-Aliasing")) {
                auto& renderer = m_engine.GetRenderer();
                const auto active_sample_count =
                    renderer.GetMSAASampleCount();
                for (const auto& option : MSAASampleOptions) {
                    const bool supported =
                        renderer.SupportsMSAASampleCount(option.sample_count);
                    ImGui::BeginDisabled(!supported);
                    if (ImGui::MenuItem(
                            option.label, nullptr,
                            active_sample_count == option.sample_count)) {
                        SetMSAASampleCount(option.sample_count);
                    }
                    ImGui::EndDisabled();
                    if (!supported && ImGui::IsItemHovered()) {
                        ImGui::SetTooltip(
                            "This GPU does not support this sample count for "
                            "the Scene color and depth formats.");
                    }
                }
                if (!m_msaa_error.empty()) {
                    ImGui::Separator();
                    ImGui::TextWrapped(
                        "%s", m_msaa_error.c_str());
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem(
                    "Stratium Dark", nullptr,
                    m_theme_preference == ThemePreference::Dark)) {
                SetTheme(ThemePreference::Dark);
            }
            if (ImGui::MenuItem(
                    "Stratium Light", nullptr,
                    m_theme_preference == ThemePreference::Light)) {
                SetTheme(ThemePreference::Light);
            }
            if (ImGui::BeginMenu("UI Scale")) {
                for (int percentage = 75; percentage <= 150; percentage += 5) {
                    const float scale = static_cast<float>(percentage) / 100.0f;
                    const std::string label = std::to_string(percentage) + "%";
                    if (ImGui::MenuItem(
                            label.c_str(), nullptr,
                            std::abs(m_ui_scale - scale) < 0.001f)) {
                        std::string error;
                        if (!save_ui_scale_preference(scale, error)) {
                            SetLastError(
                                "Could not save UI scale preference: " + error);
                        } else {
                            m_ui_scale = scale;
                        }
                    }
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Editor Font")) {
                if (m_editor_font_asset.empty()) {
                    ImGui::TextDisabled("Using built-in default font");
                } else {
                    ImGui::TextWrapped(
                        "assets/%s", m_editor_font_asset.c_str());
                    if (ImGui::MenuItem("Use Built-in Default")) {
                        QueueEditorFontChange({});
                    }
                }
                if (!m_font_asset_error.empty()) {
                    ImGui::Separator();
                    ImGui::TextWrapped("%s", m_font_asset_error.c_str());
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            ImGui::TextUnformatted("Stratium Engine Editor");
            ImGui::TextUnformatted("2D / 3D scene tools");
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();

        if (m_open_new_scene_popup_pending) {
            ImGui::OpenPopup("Create New Scene?");
            m_open_new_scene_popup_pending = false;
        }
        if (m_show_new_scene_confirmation) {
            ImGui::SetNextWindowSize({360.0f, 0.0f});
            if (ImGui::BeginPopupModal(
                    "Create New Scene?", &m_show_new_scene_confirmation,
                    ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted(
                    m_dirty
                        ? "Save the current scene before creating a new one?"
                        : "Create a new scene from a 2D or 3D template?");
                int new_scene_mode =
                    m_pending_new_scene_mode == SceneMode::TwoD ? 0 : 1;
                if (ImGui::RadioButton("2D", &new_scene_mode, 0)) {
                    m_pending_new_scene_mode = SceneMode::TwoD;
                }
                ImGui::SameLine();
                if (ImGui::RadioButton("3D", &new_scene_mode, 1)) {
                    m_pending_new_scene_mode = SceneMode::ThreeD;
                }
                ImGui::Spacing();
                if (m_dirty && ImGui::Button("Save and Create")) {
                    if (ConfirmNewScene(true)) {
                        ImGui::CloseCurrentPopup();
                    }
                }
                if (m_dirty) {
                    ImGui::SameLine();
                }
                if (ImGui::Button(m_dirty ? "Discard and Create" : "Create")) {
                    if (ConfirmNewScene(false)) {
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) {
                    CancelNewSceneConfirmation();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
        if (m_show_load_scene_confirmation) {
            ImGui::SetNextWindowSize({380.0f, 0.0f});
            if (ImGui::BeginPopupModal(
                    "Load Scene and Discard Changes?",
                    &m_show_load_scene_confirmation,
                    ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted(
                    "Save the current scene before loading the selected scene?");
                ImGui::Spacing();
                if (ImGui::Button("Save and Load")) {
                    if (ConfirmLoadScene(true)) {
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Discard and Load")) {
                    if (ConfirmLoadScene(false)) {
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) {
                    CancelLoadSceneConfirmation();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
    }

    void Editor::DrawToolbar()
    {
        ImGui::Begin(
            "Toolbar", nullptr,
            ImGuiWindowFlags_NoScrollbar |
                ImGuiWindowFlags_NoScrollWithMouse);
        const auto place_toolbar_item = [](float item_width) {
            const auto& style = ImGui::GetStyle();
            if (ImGui::GetCursorPosX() >
                    ImGui::GetWindowContentRegionMin().x &&
                ImGui::GetCursorPosX() + style.ItemSpacing.x + item_width >
                    ImGui::GetWindowContentRegionMax().x) {
                return;
            }
            ImGui::SameLine();
        };
        const auto button_width = [](const char* label) {
            return ImGui::CalcTextSize(label).x +
                ImGui::GetStyle().FramePadding.x * 2.0f;
        };
        const bool paused = m_engine.IsPaused();
        const float toolbar_height =
            std::max(30.0f, ImGui::GetFrameHeightWithSpacing());
        ImGui::BeginDisabled(!paused || m_play_session_active);
        if (ImGui::Button("New Scene", {0.0f, toolbar_height})) {
            m_show_new_scene_confirmation = true;
            m_open_new_scene_popup_pending = true;
        }
        ImGui::EndDisabled();
        place_toolbar_item(
            button_width(m_play_session_active
                             ? (paused ? "\ue13b  Resume" : "\ue12b  Pause")
                             : "\ue13b  Play"));
        if (!m_play_session_active) {
            if (ImGui::Button("\ue13b  Play", {0.0f, toolbar_height})) {
                StartPlaySession();
            }
        } else {
            if (ImGui::Button(
                    paused ? "\ue13b  Resume" : "\ue12b  Pause",
                    {0.0f, toolbar_height})) {
                if (!m_engine.SetPaused(!paused)) {
                    SetLastError("Could not change simulation state: " +
                                 m_engine.GetLastError());
                } else {
                    PushOutput(paused ? "Simulation resumed." : "Simulation paused.");
                }
            }
            place_toolbar_item(button_width("\ue169  Stop"));
            if (ImGui::Button(
                    "\ue169  Stop", {0.0f, toolbar_height})) {
                StopPlaySession();
            }
        }
        place_toolbar_item(button_width("\ue14f  Save"));
        ImGui::BeginDisabled(!paused || m_play_session_active);
        if (ImGui::Button("\ue14f  Save", {0.0f, toolbar_height})) {
            SaveScene();
        }
        ImGui::EndDisabled();
        place_toolbar_item(button_width("\ue18c  Undo"));
        ImGui::BeginDisabled(
            !paused || m_play_session_active || !CanUseHistory() ||
            !m_history->CanUndo());
        if (ImGui::Button("\ue18c  Undo", {0.0f, toolbar_height})) {
            RestoreHistoryState(false);
        }
        ImGui::EndDisabled();
        place_toolbar_item(button_width("\ue145  Redo"));
        ImGui::BeginDisabled(
            !paused || m_play_session_active || !CanUseHistory() ||
            !m_history->CanRedo());
        if (ImGui::Button("\ue145  Redo", {0.0f, toolbar_height})) {
            RestoreHistoryState(true);
        }
        ImGui::EndDisabled();
        place_toolbar_item(150.0f);
        const char* tool_names[] = {"Move (W)", "Rotate (E)", "Scale (R)"};
        int tool_index = static_cast<int>(m_transform_tool);
        ImGui::SetNextItemWidth(150.0f);
        if (ImGui::Combo("##transform_tool", &tool_index, tool_names, 3)) {
            m_transform_tool = static_cast<TransformTool>(tool_index);
            m_transform_dragging = false;
        }
        place_toolbar_item(
            ImGui::CalcTextSize("Snap").x +
            ImGui::GetFrameHeightWithSpacing());
        ImGui::Checkbox("Snap", &m_snap_enabled);
        place_toolbar_item(ImGui::CalcTextSize("3D Scene").x);
        ImGui::TextDisabled(
            m_scene_mode == SceneMode::TwoD ? "2D Scene" : "3D Scene");
        ImGui::End();
    }

    void Editor::DrawHierarchy()
    {
        ImGui::Begin("Hierarchy");
        ImGui::BeginDisabled(!m_engine.IsPaused());
        if (ImGui::Button("\ue13d  Entity")) {
            const auto entity = m_engine.GetWorld().CreateEntity("Entity");
            m_engine.GetWorld().AddTransform(entity);
            m_selected_entity = entity;
            MarkSceneChanged();
        }
        ImGui::SameLine();
        if (ImGui::Button("Create")) {
            ImGui::OpenPopup("CreateEntityPopup");
        }
        if (ImGui::BeginPopup("CreateEntityPopup")) {
            const bool two_dimensional =
                m_engine.GetWorld().get_scene_type() ==
                World::scene_type::two_dimensional;
            if (ImGui::MenuItem("2D Quad", nullptr, false, two_dimensional)) {
                CreatePrimitive(SceneMode::TwoD);
            }
            if (ImGui::MenuItem("3D Cube", nullptr, false, !two_dimensional)) {
                CreatePrimitive(SceneMode::ThreeD);
            }
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        if (!m_engine.IsPaused()) {
            ImGui::TextDisabled("Pause simulation to edit the scene.");
        }
        ImGui::TextDisabled("Right-click an entity for actions; Ctrl+D duplicates.");
        ImGui::Separator();

        const float delete_row_height =
            ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().WindowPadding.y;
        if (ImGui::BeginChild(
                "EntityTree", {0.0f, -delete_row_height},
                ImGuiChildFlags_None)) {
            const auto entities =
                m_engine.GetWorld().GetRegistry().GetAliveEntities();
            for (const auto entity : entities) {
                const auto* transform =
                    m_engine.GetWorld().TryGetTransform(entity);
                if (transform && transform->GetParent()) {
                    continue;
                }
                DrawEntityNode(entity, entities);
            }
        }
        ImGui::EndChild();
        ImGui::BeginDisabled(
            !m_engine.IsPaused() ||
            !m_engine.GetWorld().IsAlive(m_selected_entity));
        if (ImGui::Button("Delete selected", {-1.0f, 0.0f})) {
            m_entity_to_delete = m_selected_entity;
        }
        ImGui::EndDisabled();
        if (m_entity_to_delete) {
            const auto& registry = m_engine.GetWorld().GetRegistry();
            if (registry.Has<RigidBody>(m_entity_to_delete) ||
                registry.Has<RigidBody2D>(m_entity_to_delete)) {
                SetLastError(
                    "Entities with Physics bodies cannot be deleted while undo is enabled.");
            } else if (m_engine.GetWorld().DestroyEntity(m_entity_to_delete)) {
                m_selected_entity = {};
                MarkSceneChanged();
            } else {
                SetLastError("Could not delete the selected entity: " +
                             m_engine.GetWorld().GetLastError());
            }
            m_entity_to_delete = {};
        }
        if (m_entity_to_duplicate) {
            m_selected_entity = m_entity_to_duplicate;
            m_entity_to_duplicate = {};
            DuplicateSelectedEntity();
        }
        if (m_selected_entity && !m_engine.GetWorld().IsAlive(m_selected_entity)) {
            m_selected_entity = {};
        }
        ImGui::End();
    }

    void Editor::DrawEntityNode(
        ECS::Entity entity, const std::vector<ECS::Entity>& entities)
    {
        auto& world = m_engine.GetWorld();
        const auto* transform = world.TryGetTransform(entity);
        const auto name_view = world.GetEntityName(entity);
        const std::string label = name_view.empty()
            ? "Entity " + std::to_string(entity.index)
            : std::string{name_view};
        const bool has_children = std::any_of(
            entities.begin(), entities.end(), [&](ECS::Entity candidate) {
                const auto* child_transform = world.TryGetTransform(candidate);
                return child_transform && child_transform->GetParent() == entity;
            });

        ImGui::PushID(static_cast<int>(entity.index));
        ImGui::PushID(static_cast<int>(entity.generation));
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                                   ImGuiTreeNodeFlags_SpanAvailWidth;
        if (entity == m_selected_entity) {
            flags |= ImGuiTreeNodeFlags_Selected;
        }
        if (!has_children) {
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        }
        const bool opened = ImGui::TreeNodeEx("entity", flags, "%s", label.c_str());
        if (ImGui::IsItemClicked()) {
            m_selected_entity = entity;
        }
        if (ImGui::BeginPopupContextItem("EntityActions")) {
            m_selected_entity = entity;
            if (ImGui::MenuItem(
                    "Duplicate", "Ctrl+D", false, m_engine.IsPaused())) {
                m_entity_to_duplicate = entity;
            }
            if (ImGui::MenuItem(
                    "Delete", "Delete", false, m_engine.IsPaused())) {
                m_entity_to_delete = entity;
            }
            ImGui::EndPopup();
        }
        if (has_children && opened) {
            for (const auto child : entities) {
                const auto* child_transform = world.TryGetTransform(child);
                if (child_transform && child_transform->GetParent() == entity) {
                    DrawEntityNode(child, entities);
                }
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
        ImGui::PopID();
    }

    void Editor::DrawInspector()
    {
        ImGui::Begin("Inspector");
        auto& world = m_engine.GetWorld();
        if (!world.IsAlive(m_selected_entity)) {
            ImGui::TextDisabled("Select an entity to inspect its components.");
            ImGui::End();
            return;
        }

        const bool can_edit = m_engine.IsPaused();
        char name[256]{};
        const auto current_name = world.GetEntityName(m_selected_entity);
        std::snprintf(name, sizeof(name), "%.*s",
                      static_cast<int>(current_name.size()), current_name.data());
        ImGui::BeginDisabled(!can_edit);
        if (ImGui::InputText("Name", name, sizeof(name))) {
            if (world.SetEntityName(m_selected_entity, name)) {
                MarkSceneChanged(ImGui::GetActiveID());
            } else {
                SetLastError("Could not rename entity: " + world.GetLastError());
            }
        }
        ImGui::TextDisabled("Entity %u:%u", m_selected_entity.index,
                            m_selected_entity.generation);
        ImGui::Separator();

        if (auto* transform = world.TryGetTransform(m_selected_entity)) {
            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto position = transform->GetLocalPosition();
                if (ImGui::DragFloat3("Position", &position.x, 0.05f)) {
                    if (std::isfinite(position.x) && std::isfinite(position.y) &&
                        std::isfinite(position.z)) {
                        transform->SetLocalPosition(position);
                        MarkSceneChanged(ImGui::GetActiveID());
                    } else {
                        SetLastError("Transform position must contain finite values.");
                    }
                }
                auto rotation = glm::degrees(glm::eulerAngles(transform->GetLocalRotation()));
                if (ImGui::DragFloat3(
                        "Rotation", &rotation.x, 0.5f, -36000.0f, 36000.0f)) {
                    if (std::isfinite(rotation.x) && std::isfinite(rotation.y) &&
                        std::isfinite(rotation.z)) {
                        transform->SetLocalRotation(
                            glm::normalize(glm::quat(glm::radians(rotation))));
                        MarkSceneChanged(ImGui::GetActiveID());
                    } else {
                        SetLastError("Transform rotation must contain finite values.");
                    }
                }
                auto scale = transform->GetLocalScale();
                if (ImGui::DragFloat3("Scale", &scale.x, 0.05f)) {
                    if (std::isfinite(scale.x) && std::isfinite(scale.y) &&
                        std::isfinite(scale.z)) {
                        transform->SetLocalScale(scale);
                        MarkSceneChanged(ImGui::GetActiveID());
                    } else {
                        SetLastError("Transform scale must contain finite values.");
                    }
                }

                const auto parent = transform->GetParent();
                const auto parent_name_view = parent
                    ? world.GetEntityName(parent)
                    : std::string_view{"None"};
                const std::string parent_name{parent_name_view};
                if (ImGui::BeginCombo("Parent", parent_name.c_str())) {
                    if (ImGui::Selectable("None", !parent)) {
                        if (world.SetParent(m_selected_entity, {})) {
                            MarkSceneChanged(ImGui::GetActiveID());
                        } else {
                            SetLastError(world.GetLastError());
                        }
                    }
                    for (const auto candidate :
                         world.GetRegistry().GetAliveEntities()) {
                        if (candidate == m_selected_entity ||
                            !world.TryGetTransform(candidate)) {
                            continue;
                        }
                        const auto candidate_name = world.GetEntityName(candidate);
                        const std::string label = candidate_name.empty()
                            ? "Entity " + std::to_string(candidate.index)
                            : std::string{candidate_name};
                        if (ImGui::Selectable(label.c_str(), candidate == parent)) {
                            if (world.SetParent(m_selected_entity, candidate)) {
                                MarkSceneChanged(ImGui::GetActiveID());
                            } else {
                                SetLastError(world.GetLastError());
                            }
                        }
                    }
                    ImGui::EndCombo();
                }
            }
        } else if (ImGui::Button("Add Transform")) {
            world.AddTransform(m_selected_entity);
            MarkSceneChanged();
        }

        auto& registry = world.GetRegistry();
        if (world.TryGetTransform(m_selected_entity)) {
            ImGui::Separator();
            ImGui::TextDisabled("Add Component");
            if (!registry.Has<Graphics::camera_component>(m_selected_entity) &&
                ImGui::Button("Camera")) {
                registry.Emplace<Graphics::camera_component>(m_selected_entity);
                MarkSceneChanged();
            }
            if (!registry.Has<Graphics::light_component>(m_selected_entity)) {
                ImGui::SameLine();
                if (ImGui::Button("Light")) {
                    registry.Emplace<Graphics::light_component>(m_selected_entity);
                    MarkSceneChanged();
                }
            }
            ImGui::TextDisabled("Add a built-in renderable");
            const bool two_dimensional =
                m_scene_mode == SceneMode::TwoD;
            ImGui::BeginDisabled(!two_dimensional);
            if (!registry.Has<Graphics::MeshRender2D>(m_selected_entity) &&
                ImGui::Button("Add 2D Quad")) {
                registry.Emplace<Graphics::MeshRender2D>(
                    m_selected_entity,
                    Graphics::MeshRender2D{
                        m_builtin_2d_quad,
                        0,
                        true,
                        std::string{Builtin2DQuadAssetId}});
                MarkSceneChanged();
            }
            ImGui::EndDisabled();
            if (auto* camera =
                    registry.TryGet<Graphics::camera_component>(m_selected_entity)) {
                if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
                    if (ImGui::Checkbox("Primary", &camera->primary)) {
                        MarkSceneChanged(ImGui::GetActiveID());
                    }
                    if (m_scene_mode == SceneMode::TwoD) {
                        if (ImGui::DragFloat(
                                "Orthographic Height",
                                &camera->orthographic_height, 1.0f, 1.0f,
                                100000.0f)) {
                            if (std::isfinite(camera->orthographic_height) &&
                                camera->orthographic_height > 0.0f) {
                                MarkSceneChanged(ImGui::GetActiveID());
                            } else {
                                camera->orthographic_height = 720.0f;
                                SetLastError(
                                    "Camera orthographic height must be positive.");
                            }
                        }
                    } else {
                        float fov_degrees =
                            glm::degrees(camera->vertical_fov_radians);
                        if (ImGui::SliderFloat(
                                "Vertical FOV", &fov_degrees, 10.0f, 120.0f)) {
                            camera->vertical_fov_radians =
                                glm::radians(fov_degrees);
                            MarkSceneChanged(ImGui::GetActiveID());
                        }
                    }
                    float near_plane = camera->near_plane;
                    float far_plane = camera->far_plane;
                    const bool near_changed =
                        ImGui::DragFloat("Near Plane", &near_plane, 0.01f);
                    const bool far_changed =
                        ImGui::DragFloat("Far Plane", &far_plane, 1.0f);
                    if (near_changed || far_changed) {
                        if (std::isfinite(near_plane) &&
                            std::isfinite(far_plane) && near_plane > 0.0f &&
                            far_plane > near_plane) {
                            camera->near_plane = near_plane;
                            camera->far_plane = far_plane;
                            MarkSceneChanged(ImGui::GetActiveID());
                        } else {
                            SetLastError(
                                "Camera planes must be finite and far must exceed near.");
                        }
                    }
                }
            }
            if (auto* light =
                    registry.TryGet<Graphics::light_component>(m_selected_entity)) {
                if (ImGui::CollapsingHeader("Light", ImGuiTreeNodeFlags_DefaultOpen)) {
                    int light_type =
                        light->type == Graphics::light_type::directional ? 0 : 1;
                    const char* light_types[] = {"Directional", "Point"};
                    if (ImGui::Combo("Type", &light_type, light_types, 2)) {
                        light->type = light_type == 0
                            ? Graphics::light_type::directional
                            : Graphics::light_type::point;
                        MarkSceneChanged(ImGui::GetActiveID());
                    }
                    if (ImGui::ColorEdit3("Color", &light->color.x)) {
                        if (std::isfinite(light->color.r) &&
                            std::isfinite(light->color.g) &&
                            std::isfinite(light->color.b) &&
                            light->color.r >= 0.0f &&
                            light->color.g >= 0.0f &&
                            light->color.b >= 0.0f) {
                            MarkSceneChanged(ImGui::GetActiveID());
                        } else {
                            light->color = glm::vec3{1.0f};
                            SetLastError(
                                "Light color must contain finite, non-negative values.");
                        }
                    }
                    if (ImGui::DragFloat(
                            "Intensity", &light->intensity, 0.05f, 0.0f,
                            100000.0f)) {
                        if (std::isfinite(light->intensity) &&
                            light->intensity >= 0.0f) {
                            MarkSceneChanged(ImGui::GetActiveID());
                        } else {
                            light->intensity = 1.0f;
                            SetLastError("Light intensity must be non-negative.");
                        }
                    }
                    if (ImGui::Checkbox("Enabled", &light->enabled)) {
                        MarkSceneChanged(ImGui::GetActiveID());
                    }
                }
            }
            ImGui::BeginDisabled(two_dimensional);
            if (!registry.Has<Graphics::MeshRender>(m_selected_entity)) {
                if (ImGui::Button("Add 3D Cube")) {
                    registry.Emplace<Graphics::MeshRender>(
                        m_selected_entity,
                        Graphics::MeshRender{
                            m_builtin_3d_cube,
                            true,
                            std::string{Builtin3DCubeAssetId}});
                    MarkSceneChanged();
                }
            }
            ImGui::EndDisabled();
        }
        if (auto* mesh = registry.TryGet<Graphics::MeshRender>(m_selected_entity)) {
            bool remove_component = false;
            if (ImGui::CollapsingHeader("Mesh Render (3D)", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (ImGui::Checkbox("Visible##3d", &mesh->visible)) {
                    MarkSceneChanged(ImGui::GetActiveID());
                }
                ImGui::TextWrapped("Asset: %s", mesh->asset_id.c_str());
                remove_component = ImGui::Button("Remove##mesh3d");
            }
            if (remove_component) {
                registry.Remove<Graphics::MeshRender>(m_selected_entity);
                MarkSceneChanged();
            }
        }
        if (auto* mesh = registry.TryGet<Graphics::MeshRender2D>(m_selected_entity)) {
            bool remove_component = false;
            if (ImGui::CollapsingHeader("Mesh Render (2D)", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (ImGui::Checkbox("Visible##2d", &mesh->visible)) {
                    MarkSceneChanged(ImGui::GetActiveID());
                }
                int layer = mesh->layer;
                if (ImGui::InputInt("Layer", &layer)) {
                    mesh->layer = layer;
                    MarkSceneChanged(ImGui::GetActiveID());
                }
                ImGui::TextWrapped("Asset: %s", mesh->asset_id.c_str());
                if (!mesh->texture_asset_id.empty()) {
                    ImGui::TextWrapped(
                        "Texture: %s", mesh->texture_asset_id.c_str());
                    if (ImGui::ColorEdit4("Sprite Tint", &mesh->tint.x)) {
                        if (std::isfinite(mesh->tint.r) &&
                            std::isfinite(mesh->tint.g) &&
                            std::isfinite(mesh->tint.b) &&
                            std::isfinite(mesh->tint.a)) {
                            MarkSceneChanged(ImGui::GetActiveID());
                        } else {
                            mesh->tint = glm::vec4{1.0f};
                            MarkSceneChanged(ImGui::GetActiveID());
                            SetLastError(
                                "Sprite tint must contain finite values.");
                        }
                    }
                }
                remove_component = ImGui::Button("Remove##mesh2d");
            }
            if (remove_component) {
                registry.Remove<Graphics::MeshRender2D>(m_selected_entity);
                registry.Remove<Graphics::SpriteSheet>(m_selected_entity);
                MarkSceneChanged();
            }
        }
        if (auto* sheet =
                registry.TryGet<Graphics::SpriteSheet>(m_selected_entity)) {
            if (ImGui::CollapsingHeader(
                    "Sprite Sheet", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::TextWrapped(
                    "Metadata: %s", sheet->metadata_asset_id.c_str());
                const float available_width =
                    ImGui::GetContentRegionAvail().x;
                const float half_width =
                    std::max(70.0f, available_width * 0.5f);
                ImGui::TextDisabled(
                    "%u frames (%u x %u)",
                    sheet->frame_count, sheet->columns, sheet->rows);
                int current_frame =
                    static_cast<int>(sheet->current_frame);
                ImGui::SetNextItemWidth(half_width);
                if (ImGui::SliderInt(
                        "Frame", &current_frame, 0,
                        static_cast<int>(sheet->frame_count) - 1)) {
                    sheet->current_frame =
                        static_cast<std::uint32_t>(current_frame);
                    MarkSceneChanged(ImGui::GetActiveID());
                }
                if (ImGui::DragFloat(
                        "FPS", &sheet->frames_per_second, 0.1f,
                        0.0f, 240.0f)) {
                    if (!std::isfinite(sheet->frames_per_second) ||
                        sheet->frames_per_second < 0.0f) {
                        sheet->frames_per_second = 0.0f;
                    }
                    MarkSceneChanged(ImGui::GetActiveID());
                }
                if (ImGui::Checkbox("Playing", &sheet->playing)) {
                    MarkSceneChanged(ImGui::GetActiveID());
                }
                ImGui::SameLine();
                if (ImGui::Checkbox("Loop", &sheet->loop)) {
                    MarkSceneChanged(ImGui::GetActiveID());
                }
                if (ImGui::Checkbox("Ping-pong", &sheet->ping_pong)) {
                    sheet->reverse = false;
                    MarkSceneChanged(ImGui::GetActiveID());
                }
            }
        }

        auto* lua_script =
            registry.TryGet<LuaScriptComponent>(m_selected_entity);
        std::string selected_lua_asset_id;
        if (!m_selected_asset_path.empty()) {
            std::string extension = m_selected_asset_path.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            const auto relative =
                m_selected_asset_path.lexically_relative(m_project_root);
            const auto relative_string = relative.generic_string();
            if (extension == ".lua" && !relative.empty() &&
                !relative.is_absolute() && relative_string.starts_with("assets/")) {
                selected_lua_asset_id = relative_string;
            }
        }
        ImGui::Separator();
        if (lua_script) {
            ImGui::TextUnformatted("Lua Script");
            if (ImGui::Checkbox("Enabled##lua-script", &lua_script->enabled)) {
                MarkSceneChanged(ImGui::GetActiveID());
            }
            ImGui::TextWrapped("Asset: %s", lua_script->asset_id.c_str());
            ImGui::BeginDisabled(
                !can_edit || selected_lua_asset_id.empty() ||
                selected_lua_asset_id == lua_script->asset_id);
            if (ImGui::Button("Use Selected Lua Asset")) {
                lua_script->asset_id = selected_lua_asset_id;
                MarkSceneChanged();
            }
            ImGui::EndDisabled();
            if (m_play_session_active && lua_script->enabled) {
                const auto script_error =
                    m_script_engine.GetScriptError(m_selected_entity);
                if (!script_error.empty()) {
                    ImGui::TextWrapped("Runtime error: %.*s",
                        static_cast<int>(script_error.size()),
                        script_error.data());
                } else {
                    ImGui::TextDisabled("Running; source changes hot-reload automatically.");
                }
            }
            ImGui::BeginDisabled(!can_edit);
            if (ImGui::Button("Remove Lua Script")) {
                registry.Remove<LuaScriptComponent>(m_selected_entity);
                MarkSceneChanged();
            }
            ImGui::EndDisabled();
        } else {
            ImGui::BeginDisabled(!can_edit || selected_lua_asset_id.empty());
            if (ImGui::Button("Add Lua Script")) {
                registry.Emplace<LuaScriptComponent>(
                    m_selected_entity,
                    LuaScriptComponent{selected_lua_asset_id, true});
                MarkSceneChanged();
            }
            ImGui::EndDisabled();
            if (selected_lua_asset_id.empty()) {
                ImGui::TextDisabled(
                    "Select a .lua asset in Content Browser to add it.");
            }
        }
        ImGui::EndDisabled();
        ImGui::End();
    }

    bool Editor::ProjectWorldPoint(
        const glm::vec3& world_position, const glm::vec2& viewport_position,
        const glm::vec2& viewport_size, glm::vec2& screen_position) const
    {
        const glm::vec4 clip = m_view_projection * glm::vec4{world_position, 1.0f};
        if (clip.w <= 0.0001f || viewport_size.x <= 0.0f ||
            viewport_size.y <= 0.0f) {
            return false;
        }
        const glm::vec3 ndc = glm::vec3{clip} / clip.w;
        if (ndc.z < 0.0f || ndc.z > 1.0f ||
            std::abs(ndc.x) > 1.5f || std::abs(ndc.y) > 1.5f) {
            return false;
        }
        screen_position = {
            viewport_position.x + (ndc.x + 1.0f) * 0.5f * viewport_size.x,
            viewport_position.y + (1.0f - ndc.y) * 0.5f * viewport_size.y};
        return true;
    }

    void Editor::DrawTransformGizmo(
        ImDrawList* draw_list, const glm::vec2& viewport_position,
        const glm::vec2& viewport_size)
    {
        if (!m_engine.IsPaused() ||
            !m_engine.GetWorld().IsAlive(m_selected_entity)) {
            return;
        }
        auto* transform = m_engine.GetWorld().TryGetTransform(m_selected_entity);
        if (!transform) {
            return;
        }
        const glm::vec3 world_position{transform->GetWorldMatrix()[3]};
        m_transform_gizmo_world_length = m_scene_mode == SceneMode::TwoD
            ? 100.0f
            : std::max(0.5f, m_3d_distance * 0.25f);
        glm::vec2 origin;
        if (!ProjectWorldPoint(
                world_position, viewport_position, viewport_size, origin)) {
            return;
        }
        const ImVec2 origin_ui{origin.x, origin.y};
        if (m_transform_tool == TransformTool::Rotate) {
            draw_list->AddCircle(
                origin_ui, 42.0f,
                ToImGuiColorU32(Detail::GizmoRotate), 48, 2.0f);
            draw_list->AddCircleFilled(
                origin_ui, 5.0f,
                ToImGuiColorU32(Detail::GizmoCenter));
            return;
        }

        const std::array<glm::vec3, 3> axes = m_scene_mode == SceneMode::TwoD
            ? std::array<glm::vec3, 3>{{
                  {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
                  {0.0f, 0.0f, 0.0f}}}
            : std::array<glm::vec3, 3>{{
                  {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
                  {0.0f, 0.0f, 1.0f}}};
        constexpr std::array<ImU32, 3> AxisColors{{
            ToImGuiColorU32(Detail::GizmoAxisX),
            ToImGuiColorU32(Detail::GizmoAxisY),
            ToImGuiColorU32(Detail::GizmoAxisZ)}};
        for (std::size_t axis_index = 0; axis_index < axes.size(); ++axis_index) {
            if (glm::length(axes[axis_index]) == 0.0f) {
                continue;
            }
            const glm::vec3 fallback_axis = axes[axis_index];
            const glm::vec3 world_axis = NormalizeOr(
                glm::mat3{transform->GetWorldMatrix()} * axes[axis_index],
                fallback_axis);
            glm::vec2 endpoint;
            if (!ProjectWorldPoint(
                    world_position + world_axis * m_transform_gizmo_world_length,
                    viewport_position, viewport_size, endpoint)) {
                continue;
            }
            const ImVec2 end_ui{endpoint.x, endpoint.y};
            const ImU32 color = AxisColors[axis_index];
            draw_list->AddLine(origin_ui, end_ui, color, 3.0f);
            draw_list->AddCircleFilled(end_ui, 6.0f, color);
        }
        draw_list->AddCircleFilled(
            origin_ui, 5.0f,
            ToImGuiColorU32(Detail::GizmoCenter));
    }

    void Editor::DrawSceneView()
    {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.0f, 0.0f, 0.0f, 0.0f});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.0f, 0.0f, 0.0f, 0.0f});
        ImGui::SetNextWindowBgAlpha(0.0f);
        const bool visible =
            ImGui::Begin("Scene", nullptr, ImGuiWindowFlags_NoBackground);
        if (!visible) {
            m_scene_viewport = {};
            ImGui::End();
            ImGui::PopStyleColor(2);
            return;
        }
        if (m_play_session_active) {
            m_scene_viewport = {};
            ImGui::TextDisabled("Scene editing is paused while Play is active.");
            ImGui::TextDisabled("The runtime view is shown in the Game panel.");
            ImGui::End();
            ImGui::PopStyleColor(2);
            return;
        }
        if (ImGui::BeginChild(
                "SceneCanvas", {0.0f, 0.0f}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoScrollWithMouse)) {
            const ImVec2 position = ImGui::GetWindowPos();
            const ImVec2 size = ImGui::GetWindowSize();
            m_scene_viewport = {
                position.x, position.y, size.x, size.y};
            const ImVec2 canvas_end{position.x + size.x, position.y + size.y};
            auto* draw_list = ImGui::GetWindowDrawList();
            draw_list->PushClipRect(position, canvas_end, true);
            const ImVec2 grid_origin{
                position.x + size.x * 0.5f,
                position.y + size.y * 0.5f};
            const ImU32 grid_color = ImGui::GetColorU32(
                ImGuiCol_Border, 0.22f);
            const ImU32 axis_color = ImGui::GetColorU32(
                ImGuiCol_TextDisabled, 0.45f);
            if (m_scene_mode == SceneMode::TwoD) {
                constexpr float WorldGridSpacing = 48.0f;
                const float world_per_pixel =
                    (1280.0f * m_2d_zoom) / std::max(size.x, 1.0f);
                const float grid_spacing =
                    std::clamp(WorldGridSpacing / world_per_pixel, 12.0f, 160.0f);
                const ImVec2 origin{
                    grid_origin.x - m_2d_camera_position.x / world_per_pixel,
                    grid_origin.y + m_2d_camera_position.y / world_per_pixel};
                for (float x = origin.x - std::fmod(origin.x - position.x, grid_spacing);
                     x < canvas_end.x; x += grid_spacing) {
                    if (x >= position.x) {
                        draw_list->AddLine(
                            {x, position.y}, {x, canvas_end.y}, grid_color);
                    }
                }
                for (float y = origin.y - std::fmod(origin.y - position.y, grid_spacing);
                     y < canvas_end.y; y += grid_spacing) {
                    if (y >= position.y) {
                        draw_list->AddLine(
                            {position.x, y}, {canvas_end.x, y}, grid_color);
                    }
                }
                if (origin.x >= position.x && origin.x <= canvas_end.x) {
                    draw_list->AddLine(
                        {origin.x, position.y}, {origin.x, canvas_end.y},
                        axis_color, 1.5f);
                }
                if (origin.y >= position.y && origin.y <= canvas_end.y) {
                    draw_list->AddLine(
                        {position.x, origin.y}, {canvas_end.x, origin.y},
                        axis_color, 1.5f);
                }
            } else {
                constexpr float GridSpacing = 48.0f;
                for (float x = std::fmod(grid_origin.x - position.x, GridSpacing);
                     x < size.x; x += GridSpacing) {
                    draw_list->AddLine(
                        {position.x + x, position.y},
                        {position.x + x, canvas_end.y}, grid_color);
                }
                for (float y = std::fmod(grid_origin.y - position.y, GridSpacing);
                     y < size.y; y += GridSpacing) {
                    draw_list->AddLine(
                        {position.x, position.y + y},
                        {canvas_end.x, position.y + y}, grid_color);
                }
                draw_list->AddLine(
                    {grid_origin.x, position.y}, {grid_origin.x, canvas_end.y},
                    axis_color, 1.5f);
                draw_list->AddLine(
                    {position.x, grid_origin.y}, {canvas_end.x, grid_origin.y},
                    axis_color, 1.5f);
            }
            draw_list->PopClipRect();

            const glm::vec2 viewport_position{position.x, position.y};
            const glm::vec2 viewport_size{size.x, size.y};
            m_transform_gizmo_world_length = m_scene_mode == SceneMode::TwoD
                ? 100.0f
                : std::max(0.5f, m_3d_distance * 0.25f);
            const ImVec2 mouse_ui = ImGui::GetIO().MousePos;
            const glm::vec2 mouse_position{mouse_ui.x, mouse_ui.y};
            const auto compute_placement_position =
                [&](const glm::vec3& plane_point,
                    const glm::vec3& plane_normal, float snap_step,
                    bool two_dimensional, glm::vec3& placement_position) {
                    Detail::ViewportRay ray;
                    if (!Detail::ViewportMath::MakeRay(
                            mouse_position, viewport_position, viewport_size,
                            m_view_projection, ray) ||
                        !Detail::ViewportMath::IntersectPlane(
                            ray, plane_point, plane_normal,
                            placement_position)) {
                        return false;
                    }
                    if (m_snap_enabled) {
                        placement_position = Detail::ViewportMath::SnapPosition(
                            placement_position, snap_step, two_dimensional);
                    }
                    return Detail::ViewportMath::IsFinite(placement_position);
                };
            bool gizmo_hovered = false;
            if (ImGui::IsWindowHovered() && m_engine.IsPaused() &&
                m_engine.GetWorld().IsAlive(m_selected_entity)) {
                if (auto* selected_transform =
                        m_engine.GetWorld().TryGetTransform(m_selected_entity)) {
                    const glm::vec3 selected_world_position{
                        selected_transform->GetWorldMatrix()[3]};
                    glm::vec2 gizmo_origin;
                    if (ProjectWorldPoint(
                            selected_world_position, viewport_position,
                            viewport_size, gizmo_origin)) {
                        if (m_transform_tool == TransformTool::Rotate) {
                            const float radius = glm::length(
                                mouse_position - gizmo_origin);
                            gizmo_hovered = std::abs(radius - 42.0f) <= 10.0f;
                            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                                gizmo_hovered) {
                                m_transform_dragging = true;
                                m_transform_drag_axis = 2;
                                m_transform_drag_start_mouse = mouse_position;
                                m_transform_drag_start_position =
                                    selected_transform->GetLocalPosition();
                                m_transform_drag_start_scale =
                                    selected_transform->GetLocalScale();
                                m_transform_drag_start_rotation =
                                    selected_transform->GetLocalRotation();
                                if (m_scene_mode == SceneMode::TwoD) {
                                    m_transform_drag_world_axis = {0.0f, 0.0f, 1.0f};
                                } else {
                                    const float cos_pitch = std::cos(m_3d_pitch);
                                    m_transform_drag_world_axis = -glm::normalize(
                                        glm::vec3{
                                            cos_pitch * std::sin(m_3d_yaw),
                                            std::sin(m_3d_pitch),
                                            cos_pitch * std::cos(m_3d_yaw)});
                                }
                            }
                        } else {
                            const int axis_count =
                                m_scene_mode == SceneMode::TwoD ? 2 : 3;
                            const std::array<glm::vec3, 3> local_axes{{
                                {1.0f, 0.0f, 0.0f},
                                {0.0f, 1.0f, 0.0f},
                                {0.0f, 0.0f, 1.0f}}};
                            float closest_distance = 10.0f;
                            int hovered_axis = -1;
                            glm::vec3 hovered_world_axis{0.0f};
                            glm::vec2 hovered_screen_direction{0.0f};
                            float hovered_screen_length = 1.0f;
                            for (int axis = 0; axis < axis_count; ++axis) {
                                const glm::vec3 world_axis = NormalizeOr(
                                    glm::mat3{selected_transform->GetWorldMatrix()} *
                                        local_axes[static_cast<std::size_t>(axis)],
                                    local_axes[static_cast<std::size_t>(axis)]);
                                glm::vec2 endpoint;
                                if (!ProjectWorldPoint(
                                        selected_world_position +
                                            world_axis * m_transform_gizmo_world_length,
                                        viewport_position, viewport_size, endpoint)) {
                                    continue;
                                }
                                const float distance = DistanceToSegment(
                                    mouse_position, gizmo_origin, endpoint);
                                if (distance < closest_distance) {
                                    closest_distance = distance;
                                    hovered_axis = axis;
                                    hovered_world_axis = world_axis;
                                    const glm::vec2 screen_axis =
                                        endpoint - gizmo_origin;
                                    hovered_screen_length =
                                        std::max(glm::length(screen_axis), 1.0f);
                                    hovered_screen_direction =
                                        screen_axis / hovered_screen_length;
                                }
                            }
                            gizmo_hovered = hovered_axis >= 0;
                            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                                gizmo_hovered) {
                                m_transform_dragging = true;
                                m_transform_drag_axis = hovered_axis;
                                m_transform_drag_start_mouse = mouse_position;
                                m_transform_drag_screen_length =
                                    hovered_screen_length;
                                m_transform_drag_screen_direction =
                                    hovered_screen_direction;
                                m_transform_drag_start_position =
                                    selected_transform->GetLocalPosition();
                                m_transform_drag_start_scale =
                                    selected_transform->GetLocalScale();
                                m_transform_drag_start_rotation =
                                    selected_transform->GetLocalRotation();
                                m_transform_drag_world_axis = hovered_world_axis;
                            }
                        }
                    }
                }
            }

            if (m_transform_dragging) {
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
                    !m_engine.IsPaused() ||
                    !m_engine.GetWorld().IsAlive(m_selected_entity)) {
                    m_transform_dragging = false;
                    m_transform_drag_axis = -1;
                } else if (auto* transform =
                               m_engine.GetWorld().TryGetTransform(m_selected_entity)) {
                    const glm::vec2 current_mouse{
                        ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y};
                    const glm::vec3 world_position{
                        transform->GetWorldMatrix()[3]};
                    glm::vec2 origin;
                    glm::vec2 endpoint;
                    if (ProjectWorldPoint(
                            world_position, viewport_position, viewport_size, origin)) {
                        if (m_transform_tool == TransformTool::Rotate) {
                            const glm::vec2 current_vector = current_mouse - origin;
                            const float start_angle = std::atan2(
                                m_transform_drag_start_mouse.y - origin.y,
                                m_transform_drag_start_mouse.x - origin.x);
                            const float current_angle = std::atan2(
                                current_vector.y, current_vector.x);
                            const float delta_angle = std::atan2(
                                std::sin(current_angle - start_angle),
                                std::cos(current_angle - start_angle));
                            glm::vec3 local_axis = m_transform_drag_world_axis;
                            bool can_rotate = true;
                            if (const auto* parent = transform->GetParent()
                                    ? m_engine.GetWorld().TryGetTransform(
                                          transform->GetParent())
                                    : nullptr) {
                                const glm::mat3 parent_basis{
                                    parent->GetWorldMatrix()};
                                if (std::abs(glm::determinant(parent_basis)) <=
                                    1.0e-8f) {
                                    SetLastError(
                                        "Cannot rotate under a singular parent Transform.");
                                    can_rotate = false;
                                } else {
                                    local_axis = NormalizeOr(
                                        glm::inverse(parent_basis) * local_axis,
                                        local_axis);
                                }
                            }
                            if (can_rotate) {
                                transform->SetLocalRotation(glm::normalize(
                                    glm::angleAxis(delta_angle, local_axis) *
                                    m_transform_drag_start_rotation));
                                MarkSceneChanged(TransformGizmoInteractionId);
                            }
                        } else {
                            const float delta_pixels = glm::dot(
                                current_mouse - m_transform_drag_start_mouse,
                                m_transform_drag_screen_direction);
                            const float delta_fraction = delta_pixels /
                                m_transform_drag_screen_length;
                            if (m_transform_tool == TransformTool::Translate) {
                                float amount =
                                    delta_fraction * m_transform_gizmo_world_length;
                                const float snap_step =
                                    m_scene_mode == SceneMode::TwoD ? 10.0f : 0.5f;
                                if (m_snap_enabled) {
                                    amount = std::round(amount / snap_step) * snap_step;
                                }
                                glm::vec3 local_delta =
                                    m_transform_drag_world_axis * amount;
                                bool can_translate = true;
                                if (const auto parent_entity = transform->GetParent()) {
                                    if (const auto* parent =
                                            m_engine.GetWorld().TryGetTransform(
                                                parent_entity)) {
                                        const glm::mat4 parent_world =
                                            parent->GetWorldMatrix();
                                        if (std::abs(glm::determinant(parent_world)) <=
                                            1.0e-8f) {
                                            SetLastError(
                                                "Cannot move under a singular parent Transform.");
                                            can_translate = false;
                                        } else {
                                            local_delta = glm::vec3{
                                                glm::inverse(parent_world) *
                                                glm::vec4{local_delta, 0.0f}};
                                        }
                                    }
                                }
                                if (can_translate) {
                                    transform->SetLocalPosition(
                                        m_transform_drag_start_position + local_delta);
                                    MarkSceneChanged(TransformGizmoInteractionId);
                                }
                            } else {
                                float amount = delta_fraction * 1.5f;
                                if (m_snap_enabled) {
                                    amount = std::round(amount / 0.1f) * 0.1f;
                                }
                                auto scale = m_transform_drag_start_scale;
                                scale[static_cast<std::size_t>(
                                    m_transform_drag_axis)] = std::max(
                                    0.01f,
                                    scale[static_cast<std::size_t>(
                                        m_transform_drag_axis)] + amount);
                                transform->SetLocalScale(scale);
                            }
                            if (m_transform_tool == TransformTool::Scale) {
                                MarkSceneChanged(TransformGizmoInteractionId);
                            }
                        }
                    }
                }
            } else if (!gizmo_hovered && ImGui::IsWindowHovered() &&
                       ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                auto& world = m_engine.GetWorld();
                Detail::ViewportRay ray;
                if (Detail::ViewportMath::MakeRay(
                        mouse_position, viewport_position, viewport_size,
                        m_view_projection, ray)) {
                    std::vector<Detail::ViewportPickTarget> pick_targets;
                    std::vector<ECS::Entity> pick_entities;
                    auto& registry = world.GetRegistry();
                    const auto append_pick_target =
                        [&](ECS::Entity entity, Transform& transform,
                            Graphics::MeshHandle mesh_handle, bool visible,
                            std::int32_t layer) {
                            Graphics::MeshBounds mesh_bounds;
                            if (!visible ||
                                !m_engine.GetRenderer().GetMeshBounds(
                                    mesh_handle, mesh_bounds)) {
                                return;
                            }
                            pick_entities.push_back(entity);
                            pick_targets.push_back({
                                transform.GetWorldMatrix(),
                                {mesh_bounds.minimum, mesh_bounds.maximum},
                                layer,
                                true});
                        };
                    if (m_scene_mode == SceneMode::TwoD) {
                        registry.Each<Transform, Graphics::MeshRender2D>(
                            [&](ECS::Entity entity, Transform& transform,
                                Graphics::MeshRender2D& mesh) {
                                append_pick_target(
                                    entity, transform, mesh.mesh, mesh.visible,
                                    mesh.layer);
                            });
                    } else {
                        registry.Each<Transform, Graphics::MeshRender>(
                            [&](ECS::Entity entity, Transform& transform,
                                Graphics::MeshRender& mesh) {
                                append_pick_target(
                                    entity, transform, mesh.mesh, mesh.visible,
                                    0);
                            });
                    }
                    const auto selected_index =
                        m_scene_mode == SceneMode::TwoD
                        ? Detail::ViewportMath::PickTopmost2D(ray, pick_targets)
                        : Detail::ViewportMath::PickNearest3D(ray, pick_targets);
                    m_selected_entity = selected_index
                        ? pick_entities[*selected_index]
                        : ECS::Entity{};
                }
            }

            if (ImGui::IsWindowHovered()) {
                const ImGuiIO& io = ImGui::GetIO();
                if (m_scene_mode == SceneMode::TwoD &&
                    !m_transform_dragging) {
                    if (io.MouseWheel != 0.0f) {
                        m_2d_zoom = std::clamp(
                            m_2d_zoom * std::pow(0.88f, io.MouseWheel),
                            0.1f,
                            10.0f);
                    }
                    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
                        const float world_per_pixel =
                            (1280.0f * m_2d_zoom) / std::max(size.x, 1.0f);
                        m_2d_camera_position.x -= io.MouseDelta.x * world_per_pixel;
                        m_2d_camera_position.y -= io.MouseDelta.y * world_per_pixel;
                    }
                } else if (!m_transform_dragging) {
                    if (io.MouseWheel != 0.0f) {
                        m_3d_distance = std::clamp(
                            m_3d_distance * std::pow(0.88f, io.MouseWheel),
                            1.0f,
                            500.0f);
                    }
                    if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
                        m_3d_yaw -= io.MouseDelta.x * 0.008f;
                        m_3d_pitch = std::clamp(
                            m_3d_pitch - io.MouseDelta.y * 0.008f,
                            -1.45f,
                            1.45f);
                    }
                    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
                        const float world_per_pixel =
                            (2.0f * m_3d_distance *
                             std::tan(0.7853981634f * 0.5f)) /
                            std::max(size.y, 1.0f);
                        const glm::vec3 right{
                            std::cos(m_3d_yaw), 0.0f, -std::sin(m_3d_yaw)};
                        const glm::vec3 up{
                            -std::sin(m_3d_yaw) * std::sin(m_3d_pitch),
                            std::cos(m_3d_pitch),
                            -std::cos(m_3d_yaw) * std::sin(m_3d_pitch)};
                        m_3d_camera_target -=
                            (right * io.MouseDelta.x - up * io.MouseDelta.y) *
                            world_per_pixel;
                    }
                }
            }
            if (!m_transform_dragging && !gizmo_hovered &&
                ImGui::IsWindowHovered() &&
                ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            } else if (gizmo_hovered || m_transform_dragging) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }
            DrawTransformGizmo(draw_list, viewport_position, viewport_size);

            if (ImGui::BeginDragDropTargetCustom(
                    ImRect(position, canvas_end),
                    ImGui::GetID("SceneCanvasDropTarget"))) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(
                        "STRATIUM_MESH_ASSET")) {
                    const std::string_view asset_id{
                        static_cast<const char*>(payload->Data),
                        payload->DataSize > 0
                            ? static_cast<std::size_t>(payload->DataSize - 1)
                            : 0};
                    const auto asset = std::find_if(
                        BuiltinMeshAssets.begin(), BuiltinMeshAssets.end(),
                        [asset_id](const BuiltinMeshAsset& item) {
                            return item.id == asset_id;
                        });
                    if (asset != BuiltinMeshAssets.end()) {
                        glm::vec3 placement_position{0.0f};
                        if (asset->mode != m_scene_mode) {
                            SetLastError(
                                asset->mode == SceneMode::TwoD
                                    ? "2D meshes can only be placed in a 2D Scene."
                                    : "3D meshes can only be placed in a 3D Scene.");
                        } else {
                            const bool is_2d =
                                m_scene_mode == SceneMode::TwoD;
                            if (!compute_placement_position(
                                    glm::vec3{0.0f},
                                    is_2d ? glm::vec3{0.0f, 0.0f, 1.0f}
                                          : glm::vec3{0.0f, 1.0f, 0.0f},
                                    is_2d ? 10.0f : 0.5f, is_2d,
                                    placement_position)) {
                                SetLastError(
                                    "Could not place the mesh: invalid viewport ray or placement plane.");
                            } else {
                                CreatePrimitive(
                                    asset->mode, &placement_position);
                            }
                        }
                    }
                } else if (const ImGuiPayload* payload =
                               ImGui::AcceptDragDropPayload(
                                   "STRATIUM_SPRITE_ASSET")) {
                    if (!m_engine.IsPaused()) {
                        SetLastError(
                            "Pause simulation before placing a sprite.");
                    } else if (m_scene_mode != SceneMode::TwoD) {
                        SetLastError(
                            "PNG sprites can only be placed in a 2D scene.");
                    } else if (payload->DataSize > 1) {
                        const std::string asset_path{
                            static_cast<const char*>(payload->Data)};
                        glm::vec3 placement_position;
                        if (!compute_placement_position(
                                glm::vec3{0.0f},
                                {0.0f, 0.0f, 1.0f}, 10.0f, true,
                                placement_position)) {
                            SetLastError(
                                "Could not place the sprite: invalid viewport ray or placement plane.");
                        } else {
                            QueueSpriteFromAsset(asset_path, placement_position);
                        }
                    }
                } else if (const ImGuiPayload* payload =
                               ImGui::AcceptDragDropPayload(
                                   "STRATIUM_GLTF_ASSET")) {
                    if (!m_engine.IsPaused()) {
                        SetLastError(
                            "Pause simulation before placing a 3D model.");
                    } else if (m_scene_mode != SceneMode::ThreeD) {
                        SetLastError(
                            "GLB models can only be placed in a 3D scene.");
                    } else if (payload->DataSize > 1 &&
                               static_cast<const char*>(payload->Data)
                                       [payload->DataSize - 1] == '\0') {
                        const std::string asset_path{
                            static_cast<const char*>(payload->Data),
                            static_cast<std::size_t>(payload->DataSize - 1)};
                        glm::vec3 placement_position;
                        if (!compute_placement_position(
                                glm::vec3{0.0f}, {0.0f, 1.0f, 0.0f},
                                0.5f, false,
                                placement_position)) {
                            SetLastError(
                                "Could not place the GLB model: invalid viewport ray or ground-plane intersection.");
                        } else {
                            QueueGltfFromAsset(asset_path, placement_position);
                        }
                    }
                } else if (const ImGuiPayload* payload =
                               ImGui::AcceptDragDropPayload(
                                   "STRATIUM_OBJ_ASSET")) {
                    if (!m_engine.IsPaused()) {
                        SetLastError(
                            "Pause simulation before placing a 3D model.");
                    } else if (m_scene_mode != SceneMode::ThreeD) {
                        SetLastError(
                            "OBJ models can only be placed in a 3D scene.");
                    } else if (payload->DataSize > 1 &&
                               static_cast<const char*>(payload->Data)
                                       [payload->DataSize - 1] == '\0') {
                        const std::string asset_path{
                            static_cast<const char*>(payload->Data),
                            static_cast<std::size_t>(payload->DataSize - 1)};
                        glm::vec3 placement_position;
                        if (!compute_placement_position(
                                glm::vec3{0.0f}, {0.0f, 1.0f, 0.0f},
                                0.5f, false,
                                placement_position)) {
                            SetLastError(
                                "Could not place the OBJ model: invalid viewport ray or ground-plane intersection.");
                        } else {
                            QueueObjFromAsset(asset_path, placement_position);
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }
            ImGui::SetCursorPos({12.0f, 12.0f});
            ImGui::TextColored(
                ToImGuiColor(Detail::GetEditorPalette(m_light_theme).text),
                m_scene_mode == SceneMode::TwoD ? "2D Scene" : "3D Scene");
            ImGui::SameLine();
            ImGui::TextDisabled(
                m_scene_mode == SceneMode::TwoD
                    ? "Middle-drag: pan | Wheel: zoom"
                    : "Right-drag: orbit | Middle-drag: pan | Wheel: zoom");
            if (!m_engine.IsPaused()) {
                ImGui::SameLine();
                ImGui::TextColored(
                    ToImGuiColor(
                        Detail::GetEditorPalette(m_light_theme).success),
                    "RUNNING");
            }
            if (!m_scene_asset_diagnostics.empty()) {
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8.0f);
                ImGui::TextColored(
                    ToImGuiColor(
                        Detail::GetEditorPalette(m_light_theme).warning),
                    "%zu unresolved renderable asset(s) are skipped; resolved assets remain visible.",
                    m_scene_asset_diagnostics.size());
            } else if (GetVisibleRenderableCount() == 0) {
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8.0f);
                ImGui::TextDisabled(
                    m_scene_mode == SceneMode::TwoD
                        ? "No visible 2D meshes. Use Hierarchy > Create > 2D Quad."
                        : "No visible 3D meshes. Use Hierarchy > Create > 3D Cube.");
            }
        } else {
            m_scene_viewport = {};
        }
        ImGui::EndChild();
        ImGui::End();
        ImGui::PopStyleColor(2);
    }

    void Editor::DrawGameView()
    {
        if (!ImGui::Begin("Game")) {
            ImGui::End();
            return;
        }
        ImGui::TextDisabled(
            m_play_session_active
                ? "Runtime preview"
                : "Press Play to preview the running scene.");
        const bool canvas_visible = ImGui::BeginChild(
            "GameCanvas", {0.0f, 0.0f}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar |
                ImGuiWindowFlags_NoScrollWithMouse);
        if (canvas_visible && m_play_session_active) {
            m_game_view_active = true;
            const ImVec2 position = ImGui::GetWindowPos();
            const ImVec2 size = ImGui::GetWindowSize();
            m_scene_viewport = {
                position.x, position.y, size.x, size.y};
        } else if (canvas_visible) {
            m_scene_viewport = {};
            ImGui::TextDisabled("Runtime view is available while playing.");
        }
        ImGui::EndChild();
        ImGui::End();
    }

    void Editor::DrawFileSystem()
    {
        ImGui::Begin("File System");
        ImGui::TextUnformatted(m_project_display_name.c_str());
        ImGui::SameLine();
        const auto relative_directory =
            m_asset_directory.lexically_relative(m_project_root);
        if (ImGui::Button("Up") &&
            m_asset_directory != m_project_root) {
            StopAudioPreview();
            m_asset_directory = m_asset_directory.parent_path();
            m_selected_asset_path.clear();
        }
        ImGui::SameLine();
        ImGui::TextDisabled(
            "%s", relative_directory == "." ? "/" :
                      relative_directory.generic_string().c_str());
        const auto browsed_from_assets =
            m_asset_directory.lexically_relative(m_asset_root);
        const bool browsing_assets =
            !browsed_from_assets.empty() &&
            !browsed_from_assets.is_absolute() &&
            *browsed_from_assets.begin() != "..";
        std::string selected_lua_extension =
            m_selected_asset_path.extension().string();
        std::transform(
            selected_lua_extension.begin(), selected_lua_extension.end(),
            selected_lua_extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        const auto selected_relative_path =
            m_selected_asset_path.lexically_relative(m_project_root);
        const bool selected_path_in_project =
            !selected_relative_path.empty() &&
            !selected_relative_path.is_absolute() &&
            *selected_relative_path.begin() != "..";
        const bool has_selected_entry =
            selected_path_in_project && m_selected_asset_path != m_project_root;

        auto start_file_operation = [this](FileOperation operation) {
            m_file_operation = operation;
            m_file_operation_error.clear();
            m_file_operation_name.fill('\0');
            if (operation == FileOperation::Rename &&
                !m_selected_asset_path.empty()) {
                const auto filename =
                    m_selected_asset_path.filename().string();
                std::snprintf(
                    m_file_operation_name.data(), m_file_operation_name.size(),
                    "%s", filename.c_str());
            }
        };
        auto copy_selected_path = [this, has_selected_entry](bool cut) {
            if (!has_selected_entry) {
                return;
            }
            m_file_clipboard_path = m_selected_asset_path;
            m_file_clipboard_cut = cut;
            m_file_operation_error.clear();
        };
        auto request_delete = [this, has_selected_entry] {
            if (has_selected_entry) {
                m_show_file_delete_confirmation = true;
                m_open_file_delete_popup_pending = true;
            }
        };
        auto paste_clipboard = [this, relative_directory] {
            if (m_file_clipboard_path.empty()) {
                return;
            }
            const auto source_relative =
                m_file_clipboard_path.lexically_relative(m_project_root);
            if (source_relative.empty() || source_relative.is_absolute() ||
                *source_relative.begin() == "..") {
                m_file_operation_error =
                    "Clipboard entry is outside the project.";
                return;
            }
            const auto source_name = m_file_clipboard_path.filename();
            auto destination_relative = relative_directory / source_name;
            if (m_file_clipboard_cut &&
                source_relative.parent_path() == relative_directory) {
                m_file_operation_error =
                    "The selected entry is already in this folder.";
                return;
            }
            std::error_code file_error;
            if (std::filesystem::exists(
                    m_project_root / destination_relative, file_error)) {
                const bool source_is_directory =
                    std::filesystem::is_directory(
                        m_file_clipboard_path, file_error);
                const auto extension =
                    !source_is_directory && m_file_clipboard_path.has_extension()
                        ? m_file_clipboard_path.extension()
                        : std::filesystem::path{};
                const auto stem =
                    !source_is_directory && m_file_clipboard_path.has_extension()
                        ? m_file_clipboard_path.stem().string()
                        : source_name.string();
                if (file_error) {
                    m_file_operation_error =
                        "Could not inspect clipboard entry: " +
                        file_error.message();
                    return;
                }
                bool found_unused_name = false;
                for (std::size_t suffix = 1; suffix <= 1000; ++suffix) {
                    const auto copy_name =
                        stem + " copy" +
                        (suffix == 1 ? std::string{} :
                                       " " + std::to_string(suffix)) +
                        extension.string();
                    destination_relative = relative_directory / copy_name;
                    if (!std::filesystem::exists(
                            m_project_root / destination_relative, file_error)) {
                        found_unused_name = !file_error;
                        break;
                    }
                    if (file_error) {
                        break;
                    }
                }
                if (!found_unused_name) {
                    m_file_operation_error =
                        "Could not choose an unused paste filename.";
                    return;
                }
            }
            if (file_error) {
                m_file_operation_error =
                    "Could not inspect paste destination: " +
                    file_error.message();
                return;
            }
            std::string error;
            const bool succeeded = m_file_clipboard_cut
                ? m_file_system.rename(
                      source_relative, destination_relative, error)
                : m_file_system.copy(
                      source_relative, destination_relative, error);
            if (!succeeded) {
                m_file_operation_error = "Could not paste entry: " + error;
                return;
            }
            m_selected_asset_path = m_project_root / destination_relative;
            m_file_operation_error.clear();
            if (m_file_clipboard_cut) {
                m_file_clipboard_path.clear();
                m_file_clipboard_cut = false;
            }
            RefreshAssetCatalog();
        };

        if (ImGui::BeginMenu("New")) {
            if (ImGui::MenuItem("File", "Ctrl+Shift+N")) {
                start_file_operation(FileOperation::CreateFile);
            }
            if (ImGui::MenuItem("Folder")) {
                start_file_operation(FileOperation::CreateDirectory);
            }
            ImGui::BeginDisabled(!browsing_assets);
            if (ImGui::MenuItem("New Script")) {
                CreateLuaScriptAsset();
            }
            ImGui::EndDisabled();
            ImGui::EndMenu();
        }
        ImGui::SameLine();
        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Cut", "Ctrl+X", false, has_selected_entry)) {
                copy_selected_path(true);
            }
            if (ImGui::MenuItem("Copy", "Ctrl+C", false, has_selected_entry)) {
                copy_selected_path(false);
            }
            const bool can_paste = !m_file_clipboard_path.empty();
            if (ImGui::MenuItem("Paste", "Ctrl+V", false, can_paste)) {
                paste_clipboard();
            }
            if (ImGui::MenuItem(
                    "Rename", "F2", false,
                    has_selected_entry && m_engine.IsPaused())) {
                start_file_operation(FileOperation::Rename);
            }
            if (ImGui::MenuItem(
                    "Delete", "Delete", false, has_selected_entry)) {
                request_delete();
            }
            ImGui::EndMenu();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(
            !m_engine.IsPaused() || !m_lua_available ||
            !browsing_assets || selected_lua_extension != ".lua");
        if (ImGui::Button("Run Selected Lua")) {
            RunSelectedLuaAsset();
        }
        ImGui::EndDisabled();

        if (m_file_operation != FileOperation::None) {
            const char* placeholder =
                m_file_operation == FileOperation::Rename
                    ? "New name"
                    : m_file_operation == FileOperation::CreateDirectory
                        ? "Folder name"
                        : "File name";
            const bool commit_requested = ImGui::InputTextWithHint(
                "##file_operation_name", placeholder,
                m_file_operation_name.data(), m_file_operation_name.size(),
                ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            const bool commit =
                commit_requested || ImGui::Button("Create / Rename");
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                m_file_operation = FileOperation::None;
                m_file_operation_error.clear();
            } else if (commit) {
                const std::filesystem::path name{
                    m_file_operation_name.data()};
                if (name.empty() || name.filename() != name ||
                    name == "." || name == ".." ||
                    name.has_root_name() || name.has_root_directory()) {
                    m_file_operation_error =
                        "Enter a single file or folder name.";
                } else {
                    const auto source_relative =
                        m_selected_asset_path.lexically_relative(m_project_root);
                    const auto destination_relative =
                        m_file_operation == FileOperation::Rename
                            ? source_relative.parent_path() / name
                            : relative_directory / name;
                    std::string error;
                    bool succeeded = false;
                    if (m_file_operation == FileOperation::Rename) {
                        succeeded = m_file_system.rename(
                            source_relative, destination_relative, error);
                    } else if (m_file_operation ==
                               FileOperation::CreateDirectory) {
                        succeeded = m_file_system.create_directory(
                            destination_relative, error);
                    } else {
                        std::error_code file_error;
                        const bool already_exists = std::filesystem::exists(
                            m_project_root / destination_relative, file_error);
                        if (already_exists || file_error) {
                            error = file_error
                                ? "Could not inspect destination: " +
                                      file_error.message()
                                : "An entry with that name already exists.";
                        } else {
                            succeeded = m_file_system.write_text(
                                destination_relative, {}, error);
                        }
                    }
                    if (!succeeded) {
                        m_file_operation_error =
                            "File operation failed: " + error;
                    } else {
                        m_selected_asset_path =
                            m_project_root / destination_relative;
                        m_file_operation = FileOperation::None;
                        m_file_operation_error.clear();
                        RefreshAssetCatalog();
                    }
                }
            }
        }
        if (!m_file_operation_error.empty()) {
            ImGui::TextWrapped("%s", m_file_operation_error.c_str());
        }
        if (ImGui::BeginChild("ProjectEntries", {0.0f, 0.0f}, ImGuiChildFlags_Borders)) {
            std::vector<FileSystem::directory_entry> entries;
            std::string listing_error;
            if (!m_file_system.list_directory(
                    relative_directory, entries, listing_error)) {
                m_asset_browser_error =
                    "Could not read project files: " + listing_error;
            } else {
                m_asset_browser_error.clear();
                for (const auto& entry : entries) {
                    const auto path = m_project_root / entry.relative_path;
                    const auto& label = entry.name;
                    const bool is_selected = path == m_selected_asset_path;
                    const bool is_directory = entry.is_directory;
                    ImGui::PushID(path.generic_string().c_str());
                    const bool clicked = ImGui::Selectable(
                        is_directory ? (label + "/").c_str() : label.c_str(),
                        is_selected,
                        ImGuiSelectableFlags_AllowDoubleClick);
                    if (ImGui::BeginPopupContextItem("FileEntryActions")) {
                        m_selected_asset_path = path;
                        if (ImGui::MenuItem("Cut")) {
                            m_file_clipboard_path = path;
                            m_file_clipboard_cut = true;
                        }
                        if (ImGui::MenuItem("Copy")) {
                            m_file_clipboard_path = path;
                            m_file_clipboard_cut = false;
                        }
                        if (ImGui::MenuItem(
                                "Paste", nullptr, false,
                                !m_file_clipboard_path.empty())) {
                            paste_clipboard();
                        }
                        if (ImGui::MenuItem("Rename", nullptr, false,
                                            m_engine.IsPaused())) {
                            start_file_operation(FileOperation::Rename);
                        }
                        if (ImGui::MenuItem("Delete")) {
                            m_show_file_delete_confirmation = true;
                            m_open_file_delete_popup_pending = true;
                        }
                        auto context_extension = path.extension().string();
                        std::transform(
                            context_extension.begin(),
                            context_extension.end(),
                            context_extension.begin(),
                            [](unsigned char character) {
                                return static_cast<char>(
                                    std::tolower(character));
                            });
                        if (context_extension == ".lua" &&
                            ImGui::MenuItem("Open in Visual Studio Code")) {
                            OpenSelectedLuaAsset();
                        }
                        ImGui::EndPopup();
                    }
                    if (clicked) {
                        if (path != m_selected_asset_path) {
                            StopAudioPreview();
                        }
                        m_selected_asset_path = path;
                        if (is_directory) {
                            m_asset_inspection_summary.clear();
                            m_asset_inspection_error.clear();
                            if (ImGui::IsMouseDoubleClicked(0)) {
                                m_asset_directory = path;
                                m_selected_asset_path.clear();
                            }
                        } else if (!is_directory &&
                                   ImGui::IsMouseDoubleClicked(0)) {
                            auto extension = path.extension().string();
                            std::transform(
                                extension.begin(), extension.end(),
                                extension.begin(),
                                [](unsigned char character) {
                                    return static_cast<char>(
                                        std::tolower(character));
                                });
                            if (extension == ".stratium") {
                                LoadScene(path);
                            } else if (extension == ".lua") {
                                m_selected_asset_path = path;
                                OpenSelectedLuaAsset();
                            }
                        }
                        const auto asset_relative =
                            path.lexically_relative(m_asset_root);
                        const bool is_project_asset =
                            !asset_relative.empty() &&
                            !asset_relative.is_absolute() &&
                            *asset_relative.begin() != "..";
                        if (!is_directory && entry.is_regular_file &&
                            is_project_asset) {
                            InspectSelectedAsset();
                        }
                    }
                    if (!is_directory && entry.is_regular_file) {
                        auto extension = path.extension().string();
                        std::transform(
                            extension.begin(), extension.end(), extension.begin(),
                            [](unsigned char character) {
                                return static_cast<char>(std::tolower(character));
                            });
                        const bool is_image = IsImageExtension(extension);
                        const auto asset_relative =
                            path.lexically_relative(m_asset_root);
                        const bool is_project_asset =
                            !asset_relative.empty() &&
                            !asset_relative.is_absolute() &&
                            *asset_relative.begin() != "..";
                        if (is_project_asset &&
                            (is_image || extension == ".glb" ||
                             extension == ".obj") &&
                            ImGui::BeginDragDropSource()) {
                            const auto relative_path =
                                asset_relative.generic_string();
                            const char* payload_type = is_image
                                ? "STRATIUM_SPRITE_ASSET"
                                : extension == ".glb"
                                    ? "STRATIUM_GLTF_ASSET"
                                    : "STRATIUM_OBJ_ASSET";
                            ImGui::SetDragDropPayload(
                                payload_type, relative_path.c_str(),
                                relative_path.size() + 1);
                            ImGui::Text(
                                "%s: %s",
                                is_image ? "Sprite" : "3D Model",
                                label.c_str());
                            ImGui::EndDragDropSource();
                        }
                    }
                    ImGui::PopID();
                }
            }
            if (!m_asset_browser_error.empty()) {
                ImGui::TextColored(
                    ToImGuiColor(
                        Detail::GetEditorPalette(m_light_theme).error), "%s",
                    m_asset_browser_error.c_str());
            }
        }
        ImGui::EndChild();
        if (ImGui::IsWindowFocused(
                ImGuiFocusedFlags_RootAndChildWindows) &&
            !ImGui::GetIO().WantTextInput) {
            if (ImGui::IsKeyPressed(ImGuiKey_X) &&
                ImGui::GetIO().KeyCtrl && has_selected_entry) {
                copy_selected_path(true);
            } else if (ImGui::IsKeyPressed(ImGuiKey_C) &&
                       ImGui::GetIO().KeyCtrl && has_selected_entry) {
                copy_selected_path(false);
            } else if (ImGui::IsKeyPressed(ImGuiKey_V) &&
                       ImGui::GetIO().KeyCtrl && !m_file_clipboard_path.empty()) {
                paste_clipboard();
            } else if (ImGui::IsKeyPressed(ImGuiKey_F2) &&
                       has_selected_entry && m_engine.IsPaused()) {
                start_file_operation(FileOperation::Rename);
            } else if (ImGui::IsKeyPressed(ImGuiKey_Delete) &&
                       has_selected_entry) {
                request_delete();
            } else if (ImGui::IsKeyPressed(ImGuiKey_N) &&
                       ImGui::GetIO().KeyCtrl && ImGui::GetIO().KeyShift) {
                start_file_operation(FileOperation::CreateFile);
            }
        }
        if (m_open_file_delete_popup_pending) {
            ImGui::OpenPopup("Delete File System Entry?");
            m_open_file_delete_popup_pending = false;
        }
        if (m_show_file_delete_confirmation &&
            ImGui::BeginPopupModal(
                "Delete File System Entry?",
                &m_show_file_delete_confirmation,
                ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped(
                "Delete '%s' and its contents? This cannot be undone.",
                m_selected_asset_path.filename().string().c_str());
            if (ImGui::Button("Delete")) {
                std::string error;
                const auto relative_path =
                    m_selected_asset_path.lexically_relative(m_project_root);
                if (!m_file_system.remove_recursive(relative_path, error)) {
                    m_file_operation_error =
                        "Could not delete entry: " + error;
                } else {
                    StopAudioPreview();
                    m_selected_asset_path.clear();
                    RefreshAssetCatalog();
                }
                m_show_file_delete_confirmation = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                m_show_file_delete_confirmation = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::End();

        ImGui::Begin("Asset Inspector");
        if (ImGui::Button("Refresh Asset Catalog")) {
            RefreshAssetCatalog();
        }
        if (m_asset_catalog) {
            ImGui::SameLine();
            ImGui::TextDisabled(
                "%zu indexed",
                m_asset_catalog->GetEntries().size());
        }
        if (!m_asset_catalog_error.empty()) {
            ImGui::TextColored(
                ToImGuiColor(Detail::GetEditorPalette(m_light_theme).error),
                "%s", m_asset_catalog_error.c_str());
        }
        if (!m_font_asset_error.empty()) {
            ImGui::TextColored(
                ToImGuiColor(Detail::GetEditorPalette(m_light_theme).error),
                "Font: %s", m_font_asset_error.c_str());
        }
        std::error_code inspector_file_error;
        const auto inspector_asset_path =
            m_selected_asset_path.lexically_relative(m_asset_root);
        const bool inspector_path_in_assets =
            !inspector_asset_path.empty() &&
            !inspector_asset_path.is_absolute() &&
            *inspector_asset_path.begin() != "..";
        const bool inspector_has_file =
            inspector_path_in_assets &&
            !m_selected_asset_path.empty() &&
            std::filesystem::is_regular_file(
                m_selected_asset_path, inspector_file_error);
        if (!inspector_has_file) {
            ImGui::TextDisabled("Select a file inside assets/.");
        } else {
            if (ImGui::SmallButton("Refresh Metadata")) {
                InspectSelectedAsset();
            }
            const auto asset_relative_path =
                m_selected_asset_path.lexically_relative(m_asset_root);
            ImGui::TextWrapped(
                "Asset ID: assets/%s",
                asset_relative_path.generic_string().c_str());
            if (m_asset_catalog) {
                const auto* catalog_entry =
                    m_asset_catalog->Find(asset_relative_path.generic_string());
                if (catalog_entry) {
                    ImGui::Text(
                        "Source: %s",
                        Detail::GetAssetChangeName(catalog_entry->change));
                } else if (m_asset_catalog_error.empty()) {
                    ImGui::TextDisabled(
                        "Source: not indexed; refresh the asset catalog.");
                }
            }
            if (!m_asset_inspection_summary.empty()) {
                ImGui::TextWrapped("%s", m_asset_inspection_summary.c_str());
            }
            if (!m_asset_inspection_error.empty()) {
                ImGui::TextColored(
                    ToImGuiColor(
                        Detail::GetEditorPalette(m_light_theme).error), "%s",
                    m_asset_inspection_error.c_str());
            }
        }
        std::error_code selected_asset_error;
        const bool selected_asset_is_file =
            inspector_path_in_assets && !m_selected_asset_path.empty() &&
            std::filesystem::is_regular_file(
                m_selected_asset_path, selected_asset_error);
        const auto selected_extension =
            m_selected_asset_path.extension().string();
        std::string normalized_extension = selected_extension;
        std::transform(
            normalized_extension.begin(), normalized_extension.end(),
            normalized_extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        const bool selected_asset_is_image =
            IsImageExtension(normalized_extension);
        const bool selected_asset_is_ttf = normalized_extension == ".ttf";
        const bool can_edit = m_engine.IsPaused();
        ImGui::BeginDisabled(!can_edit || !selected_asset_is_file ||
                             !selected_asset_is_image);
        if (ImGui::Button("Create Sprite from Selected Image")) {
            CreateSpriteFromSelectedAsset();
        }
        ImGui::EndDisabled();
        if (selected_asset_error) {
            ImGui::TextColored(
                ToImGuiColor(
                    Detail::GetEditorPalette(m_light_theme).error),
                "Could not inspect selected asset: %s",
                selected_asset_error.message().c_str());
        }
        if (selected_asset_is_file && selected_asset_is_ttf) {
            ImGui::Separator();
            ImGui::TextUnformatted("TrueType Font");
            const auto font_asset_path =
                m_selected_asset_path.lexically_relative(m_asset_root)
                    .generic_string();
            if (m_editor_font_asset == font_asset_path) {
                if (ImGui::Button("Reload Editor Font")) {
                    QueueEditorFontChange(font_asset_path);
                }
            } else if (ImGui::Button("Use as Editor Font")) {
                QueueEditorFontChange(font_asset_path);
            }
            if (!m_editor_font_asset.empty()) {
                ImGui::SameLine();
                if (ImGui::Button("Use Default Font")) {
                    QueueEditorFontChange({});
                }
            }
        }
        ImGui::End();
    }

    void Editor::DrawAudio()
    {
        ImGui::Begin("Audio");
        auto extension = m_selected_asset_path.extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        const auto relative_asset =
            m_selected_asset_path.lexically_relative(m_asset_root);
        const bool selected_audio =
            !relative_asset.empty() && !relative_asset.is_absolute() &&
            *relative_asset.begin() != ".." &&
            (extension == ".wav" || extension == ".ogg") &&
            std::filesystem::is_regular_file(m_selected_asset_path);
        if (!selected_audio) {
            ImGui::TextDisabled("Select a WAV or OGG file under assets/.");
        } else {
            ImGui::TextUnformatted(
                m_selected_asset_path.filename().string().c_str());
            if (ImGui::SliderFloat(
                    "Volume", &m_audio_preview_volume, 0.0f, 1.0f, "%.2f") &&
                m_audio_preview_sound &&
                !m_engine.GetAudio().SetVolume(
                    m_audio_preview_sound, m_audio_preview_volume)) {
                SetLastError(
                    "Could not set audio preview volume: " +
                    m_engine.GetAudio().GetLastError());
            }
            if (ImGui::Button("Play")) {
                PlaySelectedAudioPreview();
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(!m_audio_preview_sound);
            if (ImGui::Button("Stop")) {
                StopAudioPreview();
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
    }

    void Editor::DrawLuaConsole()
    {
        ImGui::Begin("Lua");
        ImGui::TextDisabled("Lua console (LuaJIT / Lua 5.4 compatible API)");
        ImGui::BeginDisabled(!m_engine.IsPaused() || !m_lua_available);
        if (m_mono_editor_font) {
            ImGui::PushFont(m_mono_editor_font);
        }
        ImGui::InputTextMultiline(
            "##LuaSource", m_lua_source.data(), m_lua_source.size(),
            {-FLT_MIN, 92.0f});
        if (m_mono_editor_font) {
            ImGui::PopFont();
        }
        if (ImGui::Button("Run Lua")) {
            if (!m_script_engine.Execute(m_lua_source.data(), "[editor console]")) {
                SetLastError("Lua error: " + m_script_engine.GetLastError());
            } else {
                MarkSceneChanged();
                m_last_error.clear();
                PushOutput("Lua chunk executed successfully.");
            }
        }
        ImGui::EndDisabled();
        if (!m_engine.IsPaused()) {
            ImGui::TextDisabled("Pause simulation before executing editor Lua.");
        } else if (!m_lua_available) {
            ImGui::TextDisabled("Lua runtime initialization failed.");
        }
        ImGui::End();
    }

    bool Editor::OpenSelectedLuaAsset()
    {
        std::string extension = m_selected_asset_path.extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        if (extension != ".lua") {
            SetLastError(
                "Visual Studio Code integration supports Lua files only.");
            return false;
        }
        const auto relative =
            m_selected_asset_path.lexically_relative(m_project_root);
        if (relative.empty() || relative.is_absolute() ||
            *relative.begin() == "..") {
            SetLastError("The Lua script is outside the current project.");
            return false;
        }

        std::filesystem::path code_command;
        const char* local_app_data = std::getenv("LOCALAPPDATA");
        if (local_app_data) {
            const auto installed_command =
                std::filesystem::path{local_app_data} /
                "Programs/Microsoft VS Code/Code.exe";
            std::error_code ignored;
            if (std::filesystem::is_regular_file(
                    installed_command, ignored) && !ignored) {
                code_command = installed_command;
            }
        }

        std::vector<std::string> arguments;
        if (!code_command.empty()) {
            arguments = {
                code_command.string(), "--reuse-window", m_project_root.string(),
                "--goto", m_selected_asset_path.string() + ":1"};
        } else {
            const std::string command =
                "code --reuse-window \"" + m_project_root.string() +
                "\" --goto \"" + m_selected_asset_path.string() + ":1\"";
            arguments = {"cmd.exe", "/d", "/s", "/c", command};
        }
        std::vector<const char*> process_arguments;
        process_arguments.reserve(arguments.size() + 1);
        for (const auto& argument : arguments) {
            process_arguments.push_back(argument.c_str());
        }
        process_arguments.push_back(nullptr);
        SDL_Process* process =
            SDL_CreateProcess(process_arguments.data(), false);
        if (!process) {
            SetLastError(
                "Could not open the Lua script in Visual Studio Code. "
                "Ensure the 'code' command is installed and available on PATH: " +
                std::string{SDL_GetError()});
            return false;
        }
        SDL_DestroyProcess(process);
        PushOutput(
            "Opened " + relative.generic_string() +
            " in Visual Studio Code.");
        return true;
    }

    bool Editor::ConfigureVisualStudioCodeIntegration(std::string& error)
    {
        using Json = nlohmann::json;
        const auto metadata_directory =
            m_project_root / ".stratium" / "lua";
        const auto declaration_path =
            metadata_directory / "stratium.meta.lua";
        const auto lua_config_path = m_project_root / ".luarc.json";
        const auto extensions_path =
            m_project_root / ".vscode" / "extensions.json";
        std::error_code filesystem_error;
        std::filesystem::create_directories(
            metadata_directory, filesystem_error);
        if (filesystem_error) {
            error = "Could not create Lua metadata directory: " +
                    filesystem_error.message();
            return false;
        }
        std::filesystem::create_directories(
            extensions_path.parent_path(), filesystem_error);
        if (filesystem_error) {
            error = "Could not create VS Code settings directory: " +
                    filesystem_error.message();
            return false;
        }

        constexpr std::string_view LuaDeclarations = R"lua(
---@meta
---@module 'stratium'

---@class StratiumEntity
---@field index integer
---@field generation integer

---@class StratiumVec2
---@field x number
---@field y number
---@class StratiumVec3: StratiumVec2
---@field z number
---@class StratiumVec4: StratiumVec3
---@field w number
---@class StratiumQuat: StratiumVec4

---@type StratiumRuntime
local Stratium = {}

---@class StratiumRuntime
---@field Core StratiumCore
---@field Entity StratiumEntityApi
---@field ECS StratiumEcsApi
---@field Transform StratiumTransformApi
---@field Math StratiumMathApi
---@field Input StratiumInputApi
---@field Audio StratiumAudioApi
---@field Physics StratiumPhysicsApi
---@field Assets StratiumAssetsApi
---@field Graphics StratiumGraphicsApi
---@field Scene StratiumSceneApi

---@class StratiumCore
---@field is_playing fun(): boolean
---@field entity_count fun(): integer
---@type StratiumCore
Stratium.Core = {}

---@class StratiumEntityApi
---@field create fun(name: string): StratiumEntity
---@field destroy fun(entity: StratiumEntity): boolean
---@field is_alive fun(entity: StratiumEntity): boolean
---@type StratiumEntityApi
Stratium.Entity = {}

---@class StratiumEcsApi
---@field entity_count fun(): integer
---@field get_name fun(entity: StratiumEntity): string|nil
---@field set_name fun(entity: StratiumEntity, name: string): boolean
---@field find_by_name fun(name: string): StratiumEntity|nil
---@field has_transform fun(entity: StratiumEntity): boolean
---@field get_parent fun(entity: StratiumEntity): StratiumEntity|nil
---@field set_parent fun(child: StratiumEntity, parent: StratiumEntity): boolean
---@field clear_parent fun(child: StratiumEntity): boolean
---@type StratiumEcsApi
Stratium.ECS = {}

---@class StratiumTransformApi
---@field get_position fun(entity: StratiumEntity): StratiumVec3
---@field set_position fun(entity: StratiumEntity, position: StratiumVec3): boolean
---@field translate fun(entity: StratiumEntity, offset: StratiumVec3): boolean
---@field get_scale fun(entity: StratiumEntity): StratiumVec3
---@field set_scale fun(entity: StratiumEntity, scale: StratiumVec3): boolean
---@field get_rotation fun(entity: StratiumEntity): StratiumQuat
---@field set_rotation fun(entity: StratiumEntity, rotation: StratiumQuat): boolean
---@field rotate fun(entity: StratiumEntity, rotation: StratiumQuat): boolean
---@type StratiumTransformApi
Stratium.Transform = {}

---@class StratiumMathApi
---@field vec2 fun(x?: number, y?: number): StratiumVec2
---@field vec3 fun(x?: number, y?: number, z?: number): StratiumVec3
---@field vec4 fun(x?: number, y?: number, z?: number, w?: number): StratiumVec4
---@field quat fun(): StratiumQuat
---@field length fun(value: StratiumVec3): number
---@field normalize fun(value: StratiumVec3): StratiumVec3
---@field dot fun(left: StratiumVec3, right: StratiumVec3): number
---@field cross fun(left: StratiumVec3, right: StratiumVec3): StratiumVec3
---@field distance fun(left: StratiumVec3, right: StratiumVec3): number
---@field lerp fun(left: StratiumVec3, right: StratiumVec3, amount: number): StratiumVec3
---@type StratiumMathApi
Stratium.Math = {}

---@class StratiumInputApi
---@field is_available fun(): boolean
---@field is_key_down fun(name: string): boolean
---@field is_key_pressed fun(name: string): boolean
---@field is_mouse_button_down fun(button: integer): boolean
---@field is_mouse_button_pressed fun(button: integer): boolean
---@field mouse_position fun(): StratiumVec2
---@field mouse_delta fun(): StratiumVec2
---@field mouse_wheel fun(): StratiumVec2
---@field text_input fun(): string
---@type StratiumInputApi
Stratium.Input = {}

---@class StratiumAudioApi
---@field play fun(asset_id: string): boolean, string?
---@field stop fun(asset_id: string): boolean, string?
---@field is_playing fun(asset_id: string): boolean
---@field set_volume fun(asset_id: string, volume: number): boolean, string?
---@field set_master_volume fun(volume: number): boolean, string?
---@type StratiumAudioApi
Stratium.Audio = {}

---@class StratiumGraphicsApi
---@field create_quad fun(entity: StratiumEntity, color: StratiumVec4, layer?: integer): boolean, string?
---@field create_sprite fun(entity: StratiumEntity, asset_id: string, layer?: integer): boolean, string?
---@field set_visible fun(entity: StratiumEntity, visible: boolean): boolean
---@field set_layer fun(entity: StratiumEntity, layer: integer): boolean
---@field set_tint fun(entity: StratiumEntity, tint: StratiumVec4): boolean
---@field sprite_play fun(entity: StratiumEntity, loop: boolean): boolean
---@field sprite_pause fun(entity: StratiumEntity): boolean
---@field sprite_set_frame fun(entity: StratiumEntity, frame: integer): boolean
---@field sprite_state fun(entity: StratiumEntity): table|nil
---@type StratiumGraphicsApi
Stratium.Graphics = {}

---@class StratiumSceneCamera
---@field primary boolean
---@field orthographic_height number
---@field vertical_fov_radians number
---@field near_plane number
---@field far_plane number
---@class StratiumSceneLight
---@field type string
---@field color StratiumVec3
---@field intensity number
---@field enabled boolean
---@class StratiumSceneApi
---@field is_2d fun(): boolean
---@field is_3d fun(): boolean
---@field add_camera fun(entity: StratiumEntity, primary: boolean): boolean
---@field get_camera fun(entity: StratiumEntity): StratiumSceneCamera|nil
---@field set_camera fun(entity: StratiumEntity, primary: boolean, orthographic_height: number, vertical_fov_radians: number, near_plane: number, far_plane: number): boolean
---@field remove_camera fun(entity: StratiumEntity): boolean
---@field add_light fun(entity: StratiumEntity, type: string, color: StratiumVec3, intensity: number): boolean
---@field get_light fun(entity: StratiumEntity): StratiumSceneLight|nil
---@field set_light fun(entity: StratiumEntity, type: string, color: StratiumVec3, intensity: number, enabled: boolean): boolean
---@field remove_light fun(entity: StratiumEntity): boolean
---@type StratiumSceneApi
Stratium.Scene = {}

---@class StratiumPhysicsApi
---@field get_body_state fun(entity: StratiumEntity): table|nil
---@field raycast_2d fun(origin: StratiumVec2, direction: StratiumVec2, max_distance: number): table|nil, string?
---@field raycast_3d fun(origin: StratiumVec3, direction: StratiumVec3, max_distance: number): table|nil, string?
---@field set_linear_velocity_2d fun(entity: StratiumEntity, velocity: StratiumVec2): boolean
---@field set_linear_velocity_3d fun(entity: StratiumEntity, velocity: StratiumVec3): boolean
---@field apply_impulse_2d fun(entity: StratiumEntity, impulse: StratiumVec2): boolean
---@field apply_impulse_3d fun(entity: StratiumEntity, impulse: StratiumVec3): boolean
---@type StratiumPhysicsApi
Stratium.Physics = {}
---@class StratiumAssetsApi
---@field read_text fun(asset_id: string): string|nil, string?
---@type StratiumAssetsApi
Stratium.Assets = {}

---@param self StratiumEntity
function on_start(self) end
---@param self StratiumEntity
---@param dt number
function on_tick(self, dt) end
---@param self StratiumEntity
---@param dt number
function on_update(self, dt) end
---@param self StratiumEntity
function on_destroy(self) end

return Stratium
)lua";

        std::ofstream declaration_file(
            declaration_path, std::ios::binary | std::ios::trunc);
        declaration_file.write(
            LuaDeclarations.data(),
            static_cast<std::streamsize>(LuaDeclarations.size()));
        if (!declaration_file) {
            error = "Could not write Lua API declarations.";
            return false;
        }

        Json lua_config = Json::object();
        if (std::filesystem::exists(lua_config_path, filesystem_error)) {
            if (filesystem_error) {
                error = "Could not inspect .luarc.json: " +
                        filesystem_error.message();
                return false;
            }
            std::ifstream file(lua_config_path);
            try {
                file >> lua_config;
            } catch (const Json::parse_error& exception) {
                error = "Could not parse existing .luarc.json: " +
                        std::string{exception.what()};
                return false;
            }
            if (!lua_config.is_object()) {
                error = ".luarc.json must contain a JSON object.";
                return false;
            }
        } else if (filesystem_error) {
            error = "Could not inspect .luarc.json: " +
                    filesystem_error.message();
            return false;
        }

        auto& runtime = lua_config["runtime"];
        if (!runtime.is_object()) {
            runtime = Json::object();
        }
        runtime["version"] = "Lua 5.4";
        auto& workspace = lua_config["workspace"];
        if (!workspace.is_object()) {
            workspace = Json::object();
        }
        auto& library = workspace["library"];
        if (!library.is_array()) {
            library = Json::array();
        }
        const std::string library_path = ".stratium/lua";
        const auto found_library = std::find(
            library.begin(), library.end(), library_path);
        if (found_library == library.end()) {
            library.push_back(library_path);
        }
        workspace["checkThirdParty"] = false;
        auto& diagnostics = lua_config["diagnostics"];
        if (!diagnostics.is_object()) {
            diagnostics = Json::object();
        }
        diagnostics["globals"] = {
            "on_start", "on_tick", "on_update", "on_destroy",
            "on_save", "on_reload", "on_collision"};

        {
            std::ofstream file(
                lua_config_path, std::ios::binary | std::ios::trunc);
            file << lua_config.dump(4);
            if (!file) {
                error = "Could not write .luarc.json.";
                return false;
            }
        }

        if (!std::filesystem::exists(
                extensions_path, filesystem_error) && !filesystem_error) {
            const Json extensions = {
                {"recommendations", {"sumneko.lua"}}};
            std::ofstream file(
                extensions_path, std::ios::binary | std::ios::trunc);
            file << extensions.dump(4);
            if (!file) {
                error = "Could not write .vscode/extensions.json.";
                return false;
            }
        } else if (filesystem_error) {
            error = "Could not inspect .vscode/extensions.json: " +
                    filesystem_error.message();
            return false;
        }
        error.clear();
        return true;
    }

    void Editor::MigrateGeneratedLuaTemplates()
    {
        std::error_code directory_error;
        if (!std::filesystem::is_directory(
                m_asset_root, directory_error) || directory_error) {
            return;
        }
        std::filesystem::recursive_directory_iterator iterator{
            m_asset_root, std::filesystem::directory_options::skip_permission_denied,
            directory_error};
        const std::filesystem::recursive_directory_iterator end;
        while (!directory_error && iterator != end) {
            const auto path = iterator->path();
            std::error_code entry_error;
            const auto status =
                iterator->symlink_status(entry_error);
            const bool is_file =
                !entry_error &&
                std::filesystem::is_regular_file(status);
            if (!entry_error && is_file &&
                path.extension() == ".lua") {
                const auto file_size =
                    std::filesystem::file_size(path, entry_error);
                if (!entry_error && file_size > 0 &&
                    file_size <= MaximumScriptMigrationBytes) {
                    std::ifstream input(path, std::ios::binary);
                    std::string contents{
                        std::istreambuf_iterator<char>{input},
                        std::istreambuf_iterator<char>{}};
                    if (!input.bad() &&
                        Detail::MigrateGeneratedRigidbodyTemplate(contents)) {
                            std::ofstream output(
                                path, std::ios::binary | std::ios::trunc);
                            output.write(
                                contents.data(),
                                static_cast<std::streamsize>(
                                    contents.size()));
                            if (output) {
                                PushOutput(
                                    "Migrated generated Lua script: " +
                                    path.lexically_relative(
                                        m_asset_root).generic_string());
                            } else {
                                PushOutput(
                                    "Could not migrate generated Lua script: " +
                                    path.string());
                            }
                    }
                }
            }
            iterator.increment(directory_error);
        }
        if (directory_error) {
            PushOutput(
                "Lua template migration scan ended with an error: " +
                directory_error.message());
        }
    }

    void Editor::DrawDebugger()
    {
        ImGui::Begin("Debugger");
        ImGui::TextUnformatted(m_play_session_active
                                   ? (m_engine.IsPaused() ? "Paused" : "Running")
                                   : "Edit mode");
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) {
            m_output.clear();
            m_last_error.clear();
        }
        ImGui::Separator();
        if (!m_last_error.empty()) {
            ImGui::TextColored(
                ToImGuiColor(
                    Detail::GetEditorPalette(m_light_theme).error),
                "%s", m_last_error.c_str());
        }
        for (const auto& line : m_output) {
            ImGui::TextWrapped("%s", line.c_str());
        }
        if (m_output.empty() && m_last_error.empty()) {
            ImGui::TextDisabled("Errors and runtime messages appear here.");
        }
        ImGui::End();
    }

    void Editor::SetTheme(ThemePreference preference)
    {
        if (preference == ThemePreference::System) {
            preference = ThemePreference::Dark;
        }
        m_theme_preference = preference;
        const bool light = preference == ThemePreference::Light;
        m_light_theme = light;
        Detail::apply_editor_theme(light, m_rendered_ui_scale);
        m_theme_initialized = true;
        m_engine.GetRenderer().SetClearColor(ToRendererColor(
            Detail::GetEditorPalette(light).window_background));
        std::string theme;
        switch (preference) {
        case ThemePreference::System:
            theme = "dark";
            break;
        case ThemePreference::Dark:
            theme = "dark";
            break;
        case ThemePreference::Light:
            theme = "light";
            break;
        }
        const auto* msaa_option =
            FindMSAAOption(m_engine.GetRenderer().GetMSAASampleCount());
        Detail::EditorPreferences preferences{
            std::move(theme), msaa_option ? msaa_option->value : 1,
            m_ui_scale};
        std::string error;
        if (!Detail::SaveEditorPreferences(
                m_preferences_directory, preferences, error)) {
            SetLastError("Could not save editor preferences: " + error);
            return;
        }
        m_last_error.clear();
    }

    void Editor::initialize_theme()
    {
        if (m_theme_initialized) {
            return;
        }
        const bool light = m_theme_preference == ThemePreference::Light;
        m_light_theme = light;
        Detail::apply_editor_theme(light, m_rendered_ui_scale);
        m_theme_initialized = true;
        m_engine.GetRenderer().SetClearColor(ToRendererColor(
            Detail::GetEditorPalette(light).window_background));
    }

    void Editor::UpdateUIScaleAnimation()
    {
        const float difference = m_ui_scale - m_rendered_ui_scale;
        if (std::abs(difference) <= 0.001f) {
            if (m_rendered_ui_scale != m_ui_scale) {
                m_rendered_ui_scale = m_ui_scale;
                Detail::apply_editor_theme(
                    m_light_theme, m_rendered_ui_scale);
            }
            return;
        }
        const float blend =
            1.0f - std::exp(-12.0f * ImGui::GetIO().DeltaTime);
        m_rendered_ui_scale += difference * blend;
        Detail::apply_editor_theme(m_light_theme, m_rendered_ui_scale);
    }

    bool Editor::StartPlaySession()
    {
        if (m_play_session_active || !m_engine.IsPaused()) {
            SetLastError(
                "The editor can only start Play mode from a paused edit scene.");
            return false;
        }
        m_history->CommitPending();
        std::string error;
        if (!SceneSerializer::Serialize(
                m_engine.GetWorld(), m_play_snapshot, error)) {
            SetLastError(
                "Play mode is unavailable because the current scene cannot be "
                "snapshotted: " + error);
            return false;
        }
        m_play_saved_dirty = m_dirty;
        m_play_saved_scene_mode = m_scene_mode;
        m_last_reported_script_error.clear();
        m_reported_lua_diagnostics.clear();
        if (!m_script_engine.StartScripts(m_asset_root)) {
            m_play_snapshot.clear();
            SetLastError(
                "Could not start Lua scripts for Play mode: " +
                m_script_engine.GetLastError());
            return false;
        }
        ReportLuaScriptErrors();
        if (!m_engine.SetPaused(false)) {
            m_script_engine.StopScripts();
            m_play_snapshot.clear();
            SetLastError(
                "Could not start Play mode: " + m_engine.GetLastError());
            return false;
        }
        m_play_session_active = true;
        PushOutput("Play mode started; Stop will restore the edit scene.");
        m_last_error.clear();
        return true;
    }

    bool Editor::StopPlaySession()
    {
        if (!m_play_session_active) {
            return true;
        }
        if (!m_engine.SetPaused(true)) {
            SetLastError(
                "Could not pause Play mode before restoring the edit scene: " +
                m_engine.GetLastError());
            return false;
        }
        m_script_engine.StopScripts();
        std::string error;
        if (!SceneSerializer::Deserialize(
                m_engine.GetWorld(), m_play_snapshot, error)) {
            SetLastError(
                "Play mode stopped, but the edit scene snapshot could not be "
                "restored: " + error);
            return false;
        }
        m_play_snapshot.clear();
        m_play_session_active = false;
        m_dirty = m_play_saved_dirty;
        m_scene_mode = m_play_saved_scene_mode;
        m_last_reported_script_error.clear();
        m_reported_lua_diagnostics.clear();
        ResolveBuiltInMeshes();
        m_sprite_resolution_pending = true;
        m_script_engine.Shutdown();
        m_lua_available = InitializeScriptEngine();
        const auto entities = m_engine.GetWorld().GetRegistry().GetAliveEntities();
        m_selected_entity = entities.empty() ? ECS::Entity{} : entities.front();
        if (!m_lua_available) {
            SetLastError(
                "Edit scene restored, but Lua tools could not be reinitialized: " +
                m_script_engine.GetLastError());
            return false;
        }
        PushOutput("Play mode stopped; edit scene restored.");
        m_last_error.clear();
        return true;
    }

    bool Editor::ConfirmNewScene(bool save_current_scene)
    {
        if (save_current_scene && m_dirty && !SaveScene()) {
            return false;
        }
        if (!CreateNewScene(m_pending_new_scene_mode)) {
            return false;
        }
        m_show_new_scene_confirmation = false;
        return true;
    }

    bool Editor::ConfirmLoadScene(bool save_current_scene)
    {
        if (save_current_scene && !SaveScene()) {
            return false;
        }
        if (!LoadScene(m_pending_scene_path)) {
            return false;
        }
        m_show_load_scene_confirmation = false;
        m_pending_scene_path.clear();
        return true;
    }

    void Editor::CancelNewSceneConfirmation()
    {
        m_show_new_scene_confirmation = false;
    }

    void Editor::CancelLoadSceneConfirmation()
    {
        m_show_load_scene_confirmation = false;
        m_pending_scene_path.clear();
    }

    void Editor::CreateLuaScriptAsset()
    {
        const auto asset_root = m_asset_root;
        const auto relative_directory =
            m_asset_directory.lexically_relative(asset_root);
        if (relative_directory.empty() || relative_directory.is_absolute() ||
            *relative_directory.begin() == "..") {
            SetLastError(
                "Lua scripts can only be created inside the project assets directory.");
            return;
        }

        const std::string source =
            "-- Stratium Engine Rigidbody controller\n"
            "-- Attach this script and a Physics body to the same entity.\n"
            "local Stratium = require(\"stratium\")\n\n"
            "local move_speed = 5.0\n\n"
            "function on_start(self)\n"
            "    -- Add movement input here. A Rigidbody is optional until used.\n"
            "end\n\n"
            "function on_tick(self, dt)\n"
            "    local state = Stratium.Physics.get_body_state(self)\n"
            "    if state == nil then return end\n\n"
            "    local x = 0.0\n"
            "    if Stratium.Input.is_key_down(\"A\") then x = x - 1.0 end\n"
            "    if Stratium.Input.is_key_down(\"D\") then x = x + 1.0 end\n\n"
            "    if state.dimension == \"2d\" then\n"
            "        Stratium.Physics.set_linear_velocity_2d(\n"
            "            self, Stratium.Math.vec2(x * move_speed, state.velocity.y))\n"
            "    else\n"
            "        local z = 0.0\n"
            "        if Stratium.Input.is_key_down(\"W\") then z = z - 1.0 end\n"
            "        if Stratium.Input.is_key_down(\"S\") then z = z + 1.0 end\n"
            "        Stratium.Physics.set_linear_velocity_3d(\n"
            "            self, Stratium.Math.vec3(\n"
            "                x * move_speed, state.velocity.y, z * move_speed))\n"
            "    end\n"
            "end\n\n"
            "function on_update(self, dt)\n"
            "end\n";
        std::error_code filesystem_error;
        std::filesystem::create_directories(m_asset_directory, filesystem_error);
        if (filesystem_error) {
            SetLastError(
                "Could not create Lua asset directory: " +
                filesystem_error.message());
            return;
        }

        std::filesystem::path script_path;
        std::string asset_path;
        for (std::size_t suffix = 1; suffix <= 1000; ++suffix) {
            const auto filename = suffix == 1
                ? "NewScript.lua"
                : "NewScript_" + std::to_string(suffix) + ".lua";
            script_path = m_asset_directory / filename;
            const auto relative_path = script_path.lexically_relative(asset_root);
            asset_path = relative_path.generic_string();
            if (!std::filesystem::exists(script_path, filesystem_error)) {
                if (filesystem_error) {
                    SetLastError(
                        "Could not inspect Lua script path: " +
                        filesystem_error.message());
                    return;
                }
                break;
            }
            if (suffix == 1000) {
                SetLastError("Could not find an unused Lua script filename.");
                return;
            }
        }

        if (!m_engine.GetAssets().Write(asset_path, source)) {
            SetLastError(
                "Could not create Lua script asset: " +
                m_engine.GetAssets().GetLastError());
            return;
        }
        RefreshAssetCatalog();
        if (script_path != m_selected_asset_path) {
            StopAudioPreview();
        }
        m_selected_asset_path = script_path;
        InspectSelectedAsset();
        PushOutput("Created Lua script asset: " + asset_path);
    }

    void Editor::RunSelectedLuaAsset()
    {
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before executing a Lua asset.");
            return;
        }
        if (!m_lua_available) {
            SetLastError("Lua runtime is not available.");
            return;
        }
        const auto asset_root = m_asset_root;
        const auto relative_path =
            m_selected_asset_path.lexically_relative(asset_root);
        if (relative_path.empty() || relative_path.is_absolute() ||
            *relative_path.begin() == "..") {
            SetLastError("Selected Lua script must be inside project assets.");
            return;
        }
        const auto asset_path = relative_path.generic_string();
        const auto asset = m_engine.GetAssets().Load(asset_path);
        if (!asset) {
            SetLastError(
                "Could not load Lua script asset '" + asset_path + "': " +
                m_engine.GetAssets().GetLastError());
            return;
        }
        const auto* data = m_engine.GetAssets().Get(asset);
        if (!data) {
            const bool unloaded = m_engine.GetAssets().Unload(asset);
            SetLastError(
                "Loaded Lua script asset could not be accessed." +
                (unloaded
                     ? std::string{}
                     : " Asset cleanup failed: " +
                           m_engine.GetAssets().GetLastError()));
            return;
        }
        constexpr std::size_t MaximumLuaAssetBytes = 1024u * 1024u;
        bool executed = false;
        std::string execution_error;
        if (data->GetBytes().size() > MaximumLuaAssetBytes) {
            execution_error = "Lua asset exceeds the 1 MiB editor execution limit.";
        } else if (!m_script_engine.Execute(
                       data->GetText(), "@" + asset_path)) {
            execution_error = m_script_engine.GetLastError();
        } else {
            executed = true;
        }
        if (!m_engine.GetAssets().Unload(asset)) {
            SetLastError(
                "Could not release Lua script asset: " +
                m_engine.GetAssets().GetLastError());
            return;
        }
        if (!executed) {
            SetLastError("Lua error in '" + asset_path + "': " + execution_error);
            return;
        }
        MarkSceneChanged();
        m_last_error.clear();
        PushOutput("Executed Lua script: " + asset_path);
    }

    bool Editor::PlaySelectedAudioPreview()
    {
        auto& audio = m_engine.GetAudio();
        if (!audio.IsInitialized()) {
            SetLastError("Audio preview is unavailable because the Audio module is not initialized.");
            return false;
        }

        auto extension = m_selected_asset_path.extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        if (extension != ".wav" && extension != ".ogg") {
            SetLastError("Audio preview supports WAV and OGG Vorbis assets.");
            return false;
        }

        std::error_code filesystem_error;
        if (!std::filesystem::is_regular_file(
                m_selected_asset_path, filesystem_error) ||
            filesystem_error) {
            SetLastError(
                "Selected audio asset is unavailable: " +
                (filesystem_error
                     ? filesystem_error.message()
                     : m_selected_asset_path.string()));
            return false;
        }
        const auto canonical_root =
            std::filesystem::weakly_canonical(m_asset_root, filesystem_error);
        if (filesystem_error) {
            SetLastError(
                "Could not resolve project assets root: " +
                filesystem_error.message());
            return false;
        }
        const auto canonical_asset =
            std::filesystem::weakly_canonical(
                m_selected_asset_path, filesystem_error);
        if (filesystem_error) {
            SetLastError(
                "Could not resolve selected audio asset: " +
                filesystem_error.message());
            return false;
        }
        const auto relative_path =
            canonical_asset.lexically_relative(canonical_root);
        if (relative_path.empty() || relative_path.is_absolute() ||
            *relative_path.begin() == "..") {
            SetLastError("Selected audio asset must be inside project assets.");
            return false;
        }

        const auto asset_path = relative_path.generic_string();
        if (m_audio_preview_sound &&
            m_audio_preview_path == canonical_asset.generic_string()) {
            if (audio.IsPlaying(m_audio_preview_sound)) {
                m_last_error.clear();
                return true;
            }
            if (!audio.Play(m_audio_preview_sound)) {
                SetLastError(
                    "Could not play audio preview: " + audio.GetLastError());
                return false;
            }
        } else {
            if (!StopAudioPreview()) {
                return false;
            }
            m_audio_preview_sound =
                audio.LoadSound(canonical_asset.string(), true);
            if (!m_audio_preview_sound) {
                SetLastError(
                    "Could not load audio preview '" + asset_path + "': " +
                    audio.GetLastError());
                return false;
            }
            m_audio_preview_path = canonical_asset.generic_string();
            if (!audio.SetVolume(
                    m_audio_preview_sound, m_audio_preview_volume)) {
                const auto error = audio.GetLastError();
                StopAudioPreview();
                SetLastError("Could not set audio preview volume: " + error);
                return false;
            }
            if (!audio.Play(m_audio_preview_sound)) {
                const auto error = audio.GetLastError();
                StopAudioPreview();
                SetLastError("Could not play audio preview: " + error);
                return false;
            }
        }

        m_last_error.clear();
        PushOutput("Playing audio preview: " + asset_path);
        return true;
    }

    bool Editor::StopAudioPreview()
    {
        if (!m_audio_preview_sound) {
            m_audio_preview_path.clear();
            return true;
        }
        auto& audio = m_engine.GetAudio();
        if (!audio.IsInitialized()) {
            m_audio_preview_sound = {};
            m_audio_preview_path.clear();
            return true;
        }

        std::string cleanup_errors;
        if (!audio.Stop(m_audio_preview_sound)) {
            cleanup_errors =
                "stop failed: " + audio.GetLastError();
        }
        if (!audio.UnloadSound(m_audio_preview_sound)) {
            if (!cleanup_errors.empty()) {
                cleanup_errors += "; ";
            }
            cleanup_errors += "unload failed: " + audio.GetLastError();
        }
        m_audio_preview_sound = {};
        m_audio_preview_path.clear();
        if (!cleanup_errors.empty()) {
            SetLastError("Could not release audio preview: " + cleanup_errors);
            return false;
        }
        m_last_error.clear();
        return true;
    }

    void Editor::DuplicateSelectedEntity()
    {
        auto& world = m_engine.GetWorld();
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before duplicating entities.");
            return;
        }
        if (!world.IsAlive(m_selected_entity)) {
            SetLastError("Select an entity before duplicating it.");
            return;
        }
        auto& registry = world.GetRegistry();
        if (registry.Has<RigidBody>(m_selected_entity) ||
            registry.Has<RigidBody2D>(m_selected_entity)) {
            SetLastError(
                "Entities with Physics bodies cannot be duplicated yet.");
            return;
        }

        const auto* source_transform = world.TryGetTransform(m_selected_entity);
        const auto* source_3d =
            registry.TryGet<Graphics::MeshRender>(m_selected_entity);
        const auto* source_2d =
            registry.TryGet<Graphics::MeshRender2D>(m_selected_entity);
        const auto* source_script =
            registry.TryGet<LuaScriptComponent>(m_selected_entity);
        const auto* source_sprite_sheet =
            registry.TryGet<Graphics::SpriteSheet>(m_selected_entity);
        const bool has_transform = source_transform != nullptr;
        const std::optional<glm::vec3> source_position = source_transform
            ? std::optional<glm::vec3>{source_transform->GetLocalPosition()}
            : std::nullopt;
        const std::optional<glm::quat> source_rotation = source_transform
            ? std::optional<glm::quat>{source_transform->GetLocalRotation()}
            : std::nullopt;
        const std::optional<glm::vec3> source_scale = source_transform
            ? std::optional<glm::vec3>{source_transform->GetLocalScale()}
            : std::nullopt;
        const ECS::Entity source_parent =
            source_transform ? source_transform->GetParent() : ECS::Entity{};
        const std::optional<Graphics::MeshRender> mesh_3d_copy = source_3d
            ? std::optional<Graphics::MeshRender>{*source_3d}
            : std::nullopt;
        const std::optional<Graphics::MeshRender2D> mesh_2d_copy = source_2d
            ? std::optional<Graphics::MeshRender2D>{*source_2d}
            : std::nullopt;
        const std::optional<LuaScriptComponent> script_copy = source_script
            ? std::optional<LuaScriptComponent>{*source_script}
            : std::nullopt;
        const std::optional<Graphics::SpriteSheet> sprite_sheet_copy =
            source_sprite_sheet
                ? std::optional<Graphics::SpriteSheet>{*source_sprite_sheet}
                : std::nullopt;
        const auto source_name = world.GetEntityName(m_selected_entity);
        const std::string duplicate_name =
            (source_name.empty() ? "Entity" : std::string{source_name}) + " Copy";
        const ECS::Entity source_entity = m_selected_entity;
        const auto duplicate = world.CreateEntity(duplicate_name);
        try {
            if (has_transform) {
                auto& transform = world.AddTransform(duplicate);
                transform.SetLocalPosition(*source_position);
                transform.SetLocalRotation(*source_rotation);
                transform.SetLocalScale(*source_scale);
                if (source_parent && !world.SetParent(duplicate, source_parent)) {
                    throw std::runtime_error(
                        "Could not copy the entity's parent: " +
                        world.GetLastError());
                }
                auto position = *source_position;
                position.x += source_2d ? 50.0f : 1.5f;
                transform.SetLocalPosition(position);
            }
            if (mesh_3d_copy) {
                registry.Emplace<Graphics::MeshRender>(duplicate, *mesh_3d_copy);
            }
            if (mesh_2d_copy) {
                registry.Emplace<Graphics::MeshRender2D>(duplicate, *mesh_2d_copy);
            }
            if (script_copy) {
                registry.Emplace<LuaScriptComponent>(duplicate, *script_copy);
            }
            if (sprite_sheet_copy) {
                registry.Emplace<Graphics::SpriteSheet>(
                    duplicate, *sprite_sheet_copy);
            }
        } catch (const std::exception& exception) {
            std::string error =
                "Could not duplicate entity: " + std::string{exception.what()};
            if (!world.DestroyEntity(duplicate)) {
                error += "; could not remove the incomplete duplicate: " +
                         world.GetLastError();
            }
            SetLastError(std::move(error));
            return;
        }
        m_selected_entity = duplicate;
        MarkSceneChanged();
        PushOutput("Duplicated entity " + std::to_string(source_entity.index) + ".");
    }

    void Editor::CreatePrimitive(
        SceneMode mode, const glm::vec3* placement_position, bool record_history)
    {
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before creating scene objects.");
            return;
        }

        auto& world = m_engine.GetWorld();
        const auto expected_scene_type = mode == SceneMode::TwoD
            ? World::scene_type::two_dimensional
            : World::scene_type::three_dimensional;
        if (world.get_scene_type() != expected_scene_type) {
            SetLastError(
                "The requested primitive does not match the scene type.");
            return;
        }
        const bool is_2d = mode == SceneMode::TwoD;
        if (!ensure_builtin_meshes()) {
            return;
        }
        const auto mesh = ResolveMeshAsset(
            is_2d ? Builtin2DQuadAssetId : Builtin3DCubeAssetId, mode);
        if (!m_engine.GetRenderer().IsMeshValid(mesh)) {
            SetLastError("The requested built-in mesh asset is unavailable.");
            return;
        }
        const std::string name = is_2d ? "Quad" : "Cube";
        const auto entity = world.CreateEntity(name);
        auto& transform = world.AddTransform(entity);
        glm::vec3 position = placement_position
            ? *placement_position
            : is_2d
                ? glm::vec3{m_2d_camera_position, 0.0f}
                : m_3d_camera_target;
        if (!placement_position && world.IsAlive(m_selected_entity)) {
            if (const auto* selected_transform =
                    world.TryGetTransform(m_selected_entity)) {
                position = glm::vec3{selected_transform->GetWorldMatrix()[3]};
                position.x += is_2d ? 120.0f : 2.5f;
            }
        }
        transform.SetLocalPosition(position);

        if (is_2d) {
            world.GetRegistry().Emplace<Graphics::MeshRender2D>(
                entity,
                Graphics::MeshRender2D{
                    mesh,
                    0,
                    true,
                    std::string{Builtin2DQuadAssetId}});
        } else {
            world.GetRegistry().Emplace<Graphics::MeshRender>(
                entity,
                Graphics::MeshRender{
                    mesh,
                    true,
                    std::string{Builtin3DCubeAssetId}});
        }
        m_selected_entity = entity;
        m_scene_mode = mode;
        if (record_history) {
            MarkSceneChanged();
        }
        PushOutput("Created built-in " + name + ".");
    }

    void Editor::CreateSpriteFromSelectedAsset()
    {
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before creating a sprite.");
            return;
        }
        const auto asset_root = m_asset_root;
        const auto relative_path =
            m_selected_asset_path.lexically_relative(asset_root);
        if (relative_path.empty() || *relative_path.begin() == "..") {
            SetLastError("Selected sprite must be inside the project assets directory.");
            return;
        }
        const auto asset_path = relative_path.generic_string();
        QueueSpriteFromAsset(
            asset_path, glm::vec3{m_2d_camera_position, 0.0f});
    }

    void Editor::QueueSpriteFromAsset(
        std::string asset_path, const glm::vec3& placement_position)
    {
        const auto relative_path =
            std::filesystem::path{asset_path}.lexically_normal();
        auto extension = relative_path.extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        if (relative_path.empty() || relative_path.is_absolute() ||
            relative_path.has_root_name() ||
            *relative_path.begin() == ".." || !IsImageExtension(extension)) {
            SetLastError(
                "Sprite asset must be a PNG, JPEG, or KTX2 file inside the assets directory.");
            return;
        }
        asset_path = relative_path.generic_string();
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before creating a sprite.");
            return;
        }
        m_scene_mode = SceneMode::TwoD;
        m_pending_sprite_asset_path = asset_path;
        m_pending_sprite_position = placement_position;
        PushOutput("Queued sprite creation from " + asset_path + ".");
    }

    void Editor::InspectSelectedAsset()
    {
        m_asset_inspection_summary.clear();
        m_asset_inspection_error.clear();
        if (m_selected_asset_path.empty()) {
            return;
        }

        std::error_code file_error;
        const auto file_size =
            std::filesystem::file_size(m_selected_asset_path, file_error);
        if (file_error) {
            m_asset_inspection_error =
                "Could not read asset file size: " + file_error.message();
            return;
        }

        auto extension = m_selected_asset_path.extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        const auto asset_kind = IsImageExtension(extension)
            ? Detail::AssetKind::Image
            : extension == ".glb"
                ? Detail::AssetKind::GltfBinary
                : extension == ".obj"
                    ? Detail::AssetKind::ObjModel
                    : extension == ".mtl"
                        ? Detail::AssetKind::ObjMaterialLibrary
                        : extension == ".ttf"
                            ? Detail::AssetKind::TrueTypeFont
                            : extension == ".lua"
                                ? Detail::AssetKind::LuaScript
                                : extension == ".wav" || extension == ".ogg"
                                    ? Detail::AssetKind::Audio
                                    : extension == ".json"
                                        ? Detail::AssetKind::JsonData
                                        : extension == ".stratium"
                                            ? Detail::AssetKind::Scene
                                            : Detail::AssetKind::Unsupported;
        m_asset_inspection_summary =
            std::string{"Type: "} + Detail::GetAssetKindName(asset_kind) +
            "\nSize: " +
            std::to_string(file_size) + " bytes";
        if (!IsImageExtension(extension) && extension != ".glb" &&
            extension != ".obj") {
            return;
        }

        const auto relative_path =
            m_selected_asset_path.lexically_relative(m_asset_root);
        if (relative_path.empty() || relative_path.is_absolute() ||
            *relative_path.begin() == "..") {
            m_asset_inspection_error =
                "Selected asset must be inside the project assets directory.";
            return;
        }
        auto& assets = m_engine.GetAssets();
        const auto asset = assets.Load(relative_path.generic_string());
        if (!asset) {
            m_asset_inspection_error =
                "Could not load asset for inspection: " + assets.GetLastError();
            return;
        }
        const auto* data = assets.Get(asset);
        if (!data) {
            const bool unloaded = assets.Unload(asset);
            m_asset_inspection_error =
                "Loaded asset could not be accessed." +
                (unloaded
                     ? std::string{}
                     : " Asset cleanup failed: " + assets.GetLastError());
            return;
        }
        const auto& bytes = data->GetBytes();
        std::string decode_error;
        if (IsImageExtension(extension)) {
            Graphics::DecodedImage decoded_image;
            if (Graphics::DecodeImageAsset(
                    GetImageFormat(extension), bytes,
                    decoded_image, decode_error)) {
                m_asset_inspection_summary +=
                    "\nResolution: " + std::to_string(decoded_image.width) +
                    " x " + std::to_string(decoded_image.height) + " px";
                if (extension == ".png") {
                    Graphics::SpriteSheet sheet;
                    bool has_sheet = false;
                    std::string sheet_error;
                    if (!LoadSpriteSheet(
                            relative_path.generic_string(), sheet, has_sheet,
                            sheet_error)) {
                        decode_error =
                            "Sprite Sheet validation failed: " + sheet_error;
                    } else if (has_sheet) {
                        m_asset_inspection_summary +=
                            "\nSprite Sheet: " +
                            std::to_string(sheet.frame_count) + " frame(s), " +
                            std::to_string(sheet.columns) + " column(s), " +
                            std::to_string(sheet.frames_per_second) + " FPS";
                    }
                }
            }
        } else if (extension == ".glb") {
            std::string parse_error;
            const auto validate_mesh =
                [](Detail::ImportedGltfMesh&&, std::string&) { return true; };
            if (Detail::ParseGltfMeshes(
                    relative_path.generic_string(), bytes, validate_mesh,
                    parse_error)) {
                m_asset_inspection_summary +=
                    "\nImport validation: passed";
            } else {
                decode_error = "GLB import validation failed: " + parse_error;
            }
        } else {
            std::string parse_error;
            std::size_t mesh_count = 0;
            const auto resolve_material =
                [this](
                    std::string_view material_path,
                    std::vector<std::byte>& material_bytes,
                    std::string& error) {
                    const auto material_asset =
                        m_engine.GetAssets().Load(material_path);
                    if (!material_asset) {
                        error =
                            "Could not load OBJ material library '" +
                            std::string{material_path} + "': " +
                            m_engine.GetAssets().GetLastError();
                        return false;
                    }
                    const auto* material_data =
                        m_engine.GetAssets().Get(material_asset);
                    if (!material_data) {
                        error =
                            "Loaded OBJ material library could not be accessed.";
                        if (!m_engine.GetAssets().Unload(material_asset)) {
                            error +=
                                " Asset cleanup failed: " +
                                m_engine.GetAssets().GetLastError();
                        }
                        return false;
                    }
                    const auto material_bytes_view =
                        material_data->GetBytes();
                    material_bytes.assign(
                        material_bytes_view.begin(),
                        material_bytes_view.end());
                    if (!m_engine.GetAssets().Unload(material_asset)) {
                        error =
                            "Could not release OBJ material library: " +
                            m_engine.GetAssets().GetLastError();
                        return false;
                    }
                    return true;
                };
            const auto validate_mesh =
                [&mesh_count](
                    Detail::ImportedObjMesh&&, std::string&) {
                    ++mesh_count;
                    return true;
                };
            if (Detail::ParseObjMeshes(
                    relative_path.generic_string(), bytes, resolve_material,
                    validate_mesh, parse_error)) {
                m_asset_inspection_summary +=
                    "\nImport validation: passed (" +
                    std::to_string(mesh_count) + " material part(s))";
            } else {
                decode_error = "OBJ import validation failed: " + parse_error;
            }
        }
        const bool unloaded = assets.Unload(asset);
        if (!decode_error.empty()) {
            m_asset_inspection_error = std::move(decode_error);
        }
        if (!unloaded) {
            if (!m_asset_inspection_error.empty()) {
                m_asset_inspection_error += " ";
            }
            m_asset_inspection_error +=
                "Asset cleanup failed: " + assets.GetLastError();
        }
    }

    void Editor::RefreshAssetCatalog()
    {
        if (!m_asset_catalog) {
            m_asset_catalog_error = "Asset catalog is not initialized.";
            return;
        }
        std::string error;
        if (!m_asset_catalog->Refresh(
                m_asset_root,
                m_project_root / ".stratium" / "asset_catalog.v1", error)) {
            m_asset_catalog_error = std::move(error);
            return;
        }
        m_asset_catalog_error.clear();
        if (!m_selected_asset_path.empty()) {
            InspectSelectedAsset();
        }
    }

    Graphics::TextureHandle Editor::LoadSpriteTexture(
        std::string_view asset_path)
    {
        if (const auto found = m_sprite_textures.find(std::string{asset_path});
            found != m_sprite_textures.end() &&
            m_engine.GetRenderer().IsTextureValid(found->second)) {
            return found->second;
        }

        auto& assets = m_engine.GetAssets();
        const auto asset = assets.Load(asset_path);
        if (!asset) {
            SetLastError(
                "Could not load sprite asset '" + std::string{asset_path} +
                "': " + assets.GetLastError());
            return {};
        }
        const auto* data = assets.Get(asset);
        if (!data) {
            const bool released = assets.Unload(asset);
            SetLastError(
                "Could not access loaded sprite asset '" +
                std::string{asset_path} + "'" +
                (released
                     ? "."
                     : "; asset cleanup failed: " + assets.GetLastError()));
            return {};
        }

        auto& renderer = m_engine.GetRenderer();
        auto asset_extension =
            std::filesystem::path{asset_path}.extension().string();
        std::transform(
            asset_extension.begin(), asset_extension.end(),
            asset_extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        const auto texture = [&]() {
            if (asset_extension == ".jpg" || asset_extension == ".jpeg") {
                return renderer.CreateTextureFromJPEG(data->GetBytes());
            }
            if (asset_extension == ".ktx2") {
                return renderer.CreateTextureFromKTX2(data->GetBytes());
            }
            return renderer.CreateTextureFromPNG(data->GetBytes());
        }();
        const std::string renderer_error = renderer.GetLastError();
        if (!assets.Unload(asset)) {
            std::string cleanup_error;
            if (renderer.IsTextureValid(texture)) {
                if (!renderer.DestroyTexture(texture)) {
                    cleanup_error = "; GPU texture cleanup failed: " +
                                    renderer.GetLastError();
                }
            }
            SetLastError(
                "Could not release loaded sprite asset '" +
                std::string{asset_path} + "': " + assets.GetLastError() +
                cleanup_error);
            return {};
        }
        if (!renderer.IsTextureValid(texture)) {
            SetLastError(
                "Could not create sprite texture '" + std::string{asset_path} +
                "': " + renderer_error);
            return {};
        }
        m_sprite_textures.insert_or_assign(std::string{asset_path}, texture);
        return texture;
    }

    bool Editor::LoadSpriteSheet(
        std::string_view texture_asset_path,
        Graphics::SpriteSheet& sheet, bool& exists,
        std::string& error) const
    {
        exists = false;
        auto metadata_relative =
            std::filesystem::path{std::string{texture_asset_path}};
        metadata_relative += ".sprites.json";
        const auto metadata_path = m_asset_root / metadata_relative;
        std::error_code filesystem_error;
        exists = std::filesystem::is_regular_file(
            metadata_path, filesystem_error);
        if (filesystem_error) {
            error = "Could not inspect Sprite Sheet metadata: " +
                    filesystem_error.message();
            return false;
        }
        if (!exists) {
            error.clear();
            return true;
        }

        const auto file_size =
            std::filesystem::file_size(metadata_path, filesystem_error);
        if (filesystem_error || file_size == 0 ||
            file_size > 1024u * 1024u) {
            error =
                "Sprite Sheet metadata is empty, unreadable, or exceeds 1 MiB.";
            return false;
        }
        std::ifstream file(metadata_path, std::ios::binary);
        if (!file) {
            error = "Could not open Sprite Sheet metadata: " +
                    metadata_path.string();
            return false;
        }
        const std::string contents{
            std::istreambuf_iterator<char>{file},
            std::istreambuf_iterator<char>{}};
        if (file.bad()) {
            error = "Could not read Sprite Sheet metadata: " +
                    metadata_path.string();
            return false;
        }
        return Detail::ParseSpriteSheetMetadata(
            texture_asset_path, contents, sheet, error);
    }

    void Editor::ResolveSpriteTextures()
    {
        auto& registry = m_engine.GetWorld().GetRegistry();
        registry.Each<Transform, Graphics::MeshRender2D>(
            [this](ECS::Entity, Transform&, Graphics::MeshRender2D& mesh) {
                mesh.texture = mesh.texture_asset_id.empty()
                    ? Graphics::TextureHandle{}
                    : LoadSpriteTexture(mesh.texture_asset_id);
            });
    }

    void Editor::FrameSelection()
    {
        const auto* transform = m_engine.GetWorld().TryGetTransform(m_selected_entity);
        if (!transform) {
            SetLastError("Select an entity with a Transform to frame it.");
            return;
        }
        const glm::vec3 position{transform->GetWorldMatrix()[3]};
        if (m_scene_mode == SceneMode::TwoD) {
            m_2d_camera_position = {position.x, position.y};
            m_2d_zoom = 1.0f;
        } else {
            m_3d_camera_target = position;
            m_3d_distance = 5.0f;
        }
    }

    bool Editor::ResolveScenePath(
        std::string_view relative_path,
        std::filesystem::path& absolute_path,
        std::string& normalized_relative_path) const
    {
        if (relative_path.empty() ||
            relative_path.find('\0') != std::string_view::npos) {
            return false;
        }
        std::filesystem::path relative{std::string{relative_path}};
        if (relative.is_absolute() || relative.has_root_name()) {
            return false;
        }
        for (const auto& component : relative) {
            if (component == "..") {
                return false;
            }
        }
        relative = relative.lexically_normal();
        if (relative.empty() || relative == ".") {
            return false;
        }
        if (relative.generic_string().size() >= m_scene_path.size()) {
            return false;
        }
        auto extension = relative.extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        if (extension != ".stratium") {
            return false;
        }

        std::error_code error;
        const auto root = std::filesystem::weakly_canonical(m_project_root, error);
        if (error) {
            return false;
        }
        const auto requested = root / relative;
        auto resolved = std::filesystem::weakly_canonical(requested, error);
        if (error || !IsPathInside(root, resolved)) {
            return false;
        }
        absolute_path = std::move(resolved);
        normalized_relative_path = relative.generic_string();
        return true;
    }

    bool Editor::LoadProjectSettings()
    {
        Detail::ProjectSettings settings;
        std::string error;
        if (!Detail::LoadProjectSettings(
                m_project_root / ".stratium", settings, error)) {
            SetLastError("Could not load project settings: " + error);
            return false;
        }

        std::filesystem::path absolute_scene;
        std::string normalized_scene;
        if (!ResolveScenePath(
                settings.startup_scene, absolute_scene, normalized_scene)) {
            SetLastError(
                "Project startup scene path is invalid: " +
                settings.startup_scene);
            return false;
        }
        m_editor_font_asset = settings.editor_font_asset;
        std::copy(
            normalized_scene.begin(), normalized_scene.end(),
            m_scene_path.begin());
        m_scene_path[normalized_scene.size()] = '\0';
        return true;
    }

    bool Editor::SaveProjectSettings(std::string_view startup_scene)
    {
        std::filesystem::path absolute_scene;
        std::string normalized_scene;
        if (!ResolveScenePath(startup_scene, absolute_scene, normalized_scene)) {
            SetLastError("Cannot persist an invalid project scene path.");
            return false;
        }

        Detail::ProjectSettings settings;
        settings.startup_scene = normalized_scene;
        settings.editor_font_asset = m_editor_font_asset;
        std::string error;
        if (!Detail::SaveProjectSettings(
                m_project_root / ".stratium", settings, error)) {
            SetLastError("Could not save project settings: " + error);
            return false;
        }
        return true;
    }

    bool Editor::InitializeEditorFont(std::string& error)
    {
        if (!ImGui::GetCurrentContext()) {
            error = "Dear ImGui context is not initialized.";
            return false;
        }

        auto& io = ImGui::GetIO();
        io.ConfigDpiScaleFonts = true;
        m_default_editor_font = io.Fonts->Fonts.Size == 0
            ? io.Fonts->AddFontDefault()
            : io.Fonts->Fonts[0];
        if (!m_default_editor_font) {
            error = "Dear ImGui could not create its fallback font.";
            return false;
        }
        io.FontDefault = m_default_editor_font;

        if (!m_editor_font_asset.empty()) {
            ApplyEditorFont(m_editor_font_asset, error);
        }
        return true;
    }

    bool Editor::ResolveEditorFontPath(
        std::string_view relative_path,
        std::filesystem::path& absolute_path,
        std::string& normalized_relative_path) const
    {
        if (relative_path.empty() ||
            relative_path.find('\0') != std::string_view::npos) {
            return false;
        }
        std::filesystem::path relative{std::string{relative_path}};
        if (relative.is_absolute() || relative.has_root_name()) {
            return false;
        }
        for (const auto& component : relative) {
            if (component == "..") {
                return false;
            }
        }
        relative = relative.lexically_normal();
        auto extension = relative.extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        if (relative.empty() || relative == "." || extension != ".ttf") {
            return false;
        }

        std::error_code error;
        const auto root = std::filesystem::weakly_canonical(m_asset_root, error);
        if (error) {
            return false;
        }
        auto resolved =
            std::filesystem::weakly_canonical(root / relative, error);
        if (error || !IsPathInside(root, resolved)) {
            return false;
        }
        if (!std::filesystem::is_regular_file(resolved, error) || error) {
            return false;
        }
        const auto file_size = std::filesystem::file_size(resolved, error);
        if (error || file_size <= 100 ||
            file_size > MaximumEditorFontBytes) {
            return false;
        }
        absolute_path = std::move(resolved);
        normalized_relative_path = relative.generic_string();
        return true;
    }

    bool Editor::ApplyEditorFont(
        std::string_view relative_path, std::string& error)
    {
        std::filesystem::path absolute_path;
        std::string normalized_path;
        if (!ResolveEditorFontPath(
                relative_path, absolute_path, normalized_path)) {
            error =
                "Font must be a readable .ttf file inside the project assets "
                "directory, larger than 100 bytes, and no larger than 32 MiB.";
            return false;
        }
        if (!ImGui::GetCurrentContext() || !m_default_editor_font) {
            error = "Dear ImGui font atlas is not initialized.";
            return false;
        }

        auto& io = ImGui::GetIO();
        std::ifstream font_file(absolute_path, std::ios::binary);
        if (!font_file) {
            error = "Could not open TrueType font: " + absolute_path.string();
            return false;
        }
        std::error_code file_size_error;
        const auto font_file_size =
            std::filesystem::file_size(absolute_path, file_size_error);
        if (file_size_error || font_file_size <= 100 ||
            font_file_size > MaximumEditorFontBytes) {
            error = "TrueType font size is invalid: " + absolute_path.string();
            return false;
        }
        std::vector<std::byte> font_data(
            static_cast<std::size_t>(font_file_size));
        if (!font_file.read(
                reinterpret_cast<char*>(font_data.data()),
                static_cast<std::streamsize>(font_data.size())) ||
            font_file.gcount() !=
                static_cast<std::streamsize>(font_data.size())) {
            error = "Could not read TrueType font completely: " +
                    absolute_path.string();
            return false;
        }
        if (!Detail::ValidateEditorFont(font_data, error)) {
            error = "Invalid TrueType font '" + absolute_path.string() +
                    "': " + error;
            return false;
        }

        ImFontConfig font_config;
        font_config.FontDataOwnedByAtlas = false;
        ImFont* font = io.Fonts->AddFontFromMemoryTTF(
            font_data.data(), static_cast<int>(font_data.size()),
            EditorFontSizePixels, &font_config);
        if (!font) {
            error = "Could not load TrueType font: " + absolute_path.string();
            return false;
        }
        ImFont* previous_font = m_custom_editor_font;
        m_custom_editor_font = font;
        io.FontDefault = font;
        if (previous_font) {
            io.Fonts->RemoveFont(previous_font);
        }
        m_custom_editor_font_data = std::move(font_data);
        m_editor_font_asset = std::move(normalized_path);
        error.clear();
        return true;
    }

    void Editor::QueueEditorFontChange(std::string asset_path)
    {
        m_pending_editor_font_asset = std::move(asset_path);
        m_editor_font_change_pending = true;
    }

    bool Editor::SetEditorFont(std::string_view relative_path)
    {
        const std::string previous_asset = m_editor_font_asset;
        std::string error;
        if (!ApplyEditorFont(relative_path, error)) {
            m_font_asset_error = std::move(error);
            return false;
        }
        const std::string selected_asset = m_editor_font_asset;
        if (!SaveProjectSettings(m_scene_path.data())) {
            const std::string save_error = m_last_error;
            m_editor_font_asset = previous_asset;
            std::string rollback_error;
            if (previous_asset.empty()) {
                ReleaseCustomEditorFont();
            } else if (!ApplyEditorFont(previous_asset, rollback_error)) {
                m_font_asset_error =
                    save_error + " Font rollback failed: " + rollback_error;
                return false;
            }
            m_font_asset_error = save_error;
            return false;
        }
        m_font_asset_error.clear();
        m_last_error.clear();
        PushOutput("Editor font set to assets/" + selected_asset + ".");
        return true;
    }

    bool Editor::ResetEditorFont()
    {
        const std::string previous_asset = m_editor_font_asset;
        m_editor_font_asset.clear();
        if (!SaveProjectSettings(m_scene_path.data())) {
            m_editor_font_asset = previous_asset;
            m_font_asset_error = m_last_error;
            return false;
        }
        ReleaseCustomEditorFont();
        m_font_asset_error.clear();
        m_last_error.clear();
        PushOutput("Editor font reset to the built-in default.");
        return true;
    }

    void Editor::ReleaseCustomEditorFont()
    {
        if (!ImGui::GetCurrentContext()) {
            m_custom_editor_font = nullptr;
            m_default_editor_font = nullptr;
            return;
        }
        if (m_custom_editor_font) {
            auto& io = ImGui::GetIO();
            if (io.FontDefault == m_custom_editor_font) {
                io.FontDefault = m_default_editor_font;
            }
            if (io.Fonts) {
                io.Fonts->RemoveFont(m_custom_editor_font);
            }
        }
        m_custom_editor_font = nullptr;
        m_custom_editor_font_data.clear();
    }

    void Editor::LoadMSAAPreference()
    {
        Detail::EditorPreferences preferences;
        std::string error;
        if (!Detail::LoadEditorPreferences(
                m_preferences_directory, preferences, error)) {
            m_msaa_error =
                "Could not load editor preferences; using defaults: " + error;
            return;
        }

        if (preferences.theme == "dark") {
            m_theme_preference = ThemePreference::Dark;
        } else if (preferences.theme == "light") {
            m_theme_preference = ThemePreference::Light;
        } else {
            m_theme_preference = ThemePreference::Dark;
        }
        m_ui_scale = preferences.ui_scale;
        m_rendered_ui_scale = m_ui_scale;

        const auto* option = FindMSAAOption(preferences.msaa_sample_count);
        if (!option) {
            m_msaa_error = "Saved MSAA sample count is invalid; using 1x (Off).";
            return;
        }
        auto& renderer = m_engine.GetRenderer();
        if (!renderer.SupportsMSAASampleCount(option->sample_count)) {
            m_msaa_error =
                std::string{"Saved "} + option->label +
                " MSAA is unsupported by this GPU; using 1x (Off).";
            return;
        }
        if (!renderer.SetMSAASampleCount(option->sample_count)) {
            m_msaa_error =
                "Could not apply saved MSAA preference; using 1x (Off): " +
                renderer.GetLastError();
        }
    }

    bool Editor::SaveMSAAPreference(
        std::uint32_t sample_count, std::string& error)
    {
        std::string theme;
        switch (m_theme_preference) {
        case ThemePreference::System:
            theme = "dark";
            break;
        case ThemePreference::Dark:
            theme = "dark";
            break;
        case ThemePreference::Light:
            theme = "light";
            break;
        }
        return Detail::SaveEditorPreferences(
            m_preferences_directory,
            Detail::EditorPreferences{
                std::move(theme), sample_count, m_ui_scale},
            error);
    }

    bool Editor::save_ui_scale_preference(float scale, std::string& error)
    {
        const auto* option =
            FindMSAAOption(m_engine.GetRenderer().GetMSAASampleCount());
        Detail::EditorPreferences preferences{
            m_theme_preference == ThemePreference::Light ? "light" : "dark",
            option ? option->value : 1, scale};
        return Detail::SaveEditorPreferences(
            m_preferences_directory, preferences, error);
    }

    bool Editor::SetMSAASampleCount(SDL_GPUSampleCount sample_count)
    {
        const auto* option = FindMSAAOption(sample_count);
        auto& renderer = m_engine.GetRenderer();
        if (!option || !renderer.SupportsMSAASampleCount(sample_count)) {
            m_msaa_error =
                "Requested MSAA sample count is unsupported by this GPU.";
            return false;
        }

        const auto previous_sample_count = renderer.GetMSAASampleCount();
        if (!renderer.SetMSAASampleCount(sample_count)) {
            m_msaa_error =
                "Could not change Scene anti-aliasing: " +
                renderer.GetLastError();
            return false;
        }

        std::string save_error;
        if (!SaveMSAAPreference(option->value, save_error)) {
            m_msaa_error = std::move(save_error);
            if (!renderer.SetMSAASampleCount(previous_sample_count)) {
                m_msaa_error +=
                    " Renderer rollback failed: " + renderer.GetLastError();
            }
            return false;
        }
        m_msaa_error.clear();
        PushOutput(
            std::string{"Scene anti-aliasing set to "} + option->label + ".");
        return true;
    }

    void Editor::RequestLoadScene(std::filesystem::path path)
    {
        if (path.empty()) {
            path = m_scene_path.data();
        }
        std::filesystem::path absolute_path;
        std::string normalized_path;
        if (!ResolveScenePath(path.string(), absolute_path, normalized_path)) {
            SetLastError("Scene paths must be valid project-relative .stratium files.");
            return;
        }
        m_pending_scene_path = std::move(normalized_path);
        if (m_dirty) {
            m_show_load_scene_confirmation = true;
            ImGui::OpenPopup("Load Scene and Discard Changes?");
        } else {
            LoadScene(m_pending_scene_path);
        }
    }

    bool Editor::LoadScene(const std::filesystem::path& path)
    {
        if (!m_engine.IsPaused() || m_play_session_active) {
            SetLastError("Stop Play mode before loading a scene.");
            return false;
        }
        std::string error;
        const auto requested_path =
            path.empty() ? std::filesystem::path{m_scene_path.data()} : path;
        std::filesystem::path absolute_path;
        std::string normalized_path;
        if (!ResolveScenePath(
                requested_path.string(), absolute_path, normalized_path)) {
            SetLastError(
                "Scene paths must be valid project-relative .stratium files.");
            return false;
        }
        if (!SceneSerializer::Load(
                m_engine.GetWorld(), absolute_path, error)) {
            SetLastError("Could not load scene: " + error);
            return false;
        }
        std::copy(normalized_path.begin(), normalized_path.end(), m_scene_path.begin());
        m_scene_path[normalized_path.size()] = '\0';
        ResolveBuiltInMeshes();
        m_sprite_resolution_pending = true;
        m_scene_mode = m_engine.GetWorld().get_scene_type() ==
                World::scene_type::two_dimensional
            ? SceneMode::TwoD
            : SceneMode::ThreeD;
        m_script_engine.Shutdown();
        m_lua_available = InitializeScriptEngine();
        const auto loaded_entities = m_engine.GetWorld().GetRegistry().GetAliveEntities();
        m_selected_entity = loaded_entities.empty() ? ECS::Entity{} : loaded_entities.front();
        m_dirty = false;
        ResetHistory(true);
        const bool settings_saved = SaveProjectSettings(normalized_path);
        PushOutput("Loaded scene: " + absolute_path.string());
        if (!m_lua_available) {
            SetLastError("Scene loaded, but Lua tools could not be reinitialized: " +
                         m_script_engine.GetLastError());
        } else if (settings_saved) {
            m_last_error.clear();
        }
        return true;
    }

    bool Editor::SaveScene()
    {
        if (!m_engine.IsPaused() || m_play_session_active) {
            SetLastError("Stop Play mode before saving the edit scene.");
            return false;
        }
        m_history->CommitPending();
        std::string error;
        std::filesystem::path absolute_path;
        std::string normalized_path;
        if (!ResolveScenePath(
                m_scene_path.data(), absolute_path, normalized_path)) {
            SetLastError(
                "Scene paths must be valid project-relative .stratium files.");
            return false;
        }
        std::error_code filesystem_error;
        std::filesystem::create_directories(
            absolute_path.parent_path(), filesystem_error);
        if (filesystem_error) {
            SetLastError(
                "Could not create scene directory: " +
                filesystem_error.message());
            return false;
        }
        if (!SceneSerializer::Save(m_engine.GetWorld(), absolute_path, error)) {
            SetLastError("Could not save scene: " + error);
            return false;
        }
        m_dirty = false;
        m_saved_scene_snapshot = m_history->Current().scene;
        if (!SaveProjectSettings(normalized_path)) {
            return false;
        }
        m_last_error.clear();
        PushOutput("Saved scene: " + absolute_path.string());
        return true;
    }

    bool Editor::CreateNewScene(SceneMode mode)
    {
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before creating a new scene.");
            return false;
        }
        std::string new_scene_path;
        std::error_code path_error;
        for (std::size_t suffix = 1; suffix <= 1000; ++suffix) {
            const std::string scene_suffix =
                mode == SceneMode::TwoD ? "_2d" : "_3d";
            new_scene_path = suffix == 1
                ? "scenes/new_scene" + scene_suffix + ".stratium"
                : "scenes/new_scene" + scene_suffix + "_" +
                      std::to_string(suffix) + ".stratium";
            std::filesystem::path candidate;
            std::string normalized_candidate;
            if (!ResolveScenePath(
                    new_scene_path, candidate, normalized_candidate)) {
                SetLastError("Could not resolve a new project scene path.");
                return false;
            }
            if (!std::filesystem::exists(candidate, path_error)) {
                if (path_error) {
                    SetLastError(
                        "Could not inspect a new scene path: " +
                        path_error.message());
                    return false;
                }
                break;
            }
            if (suffix == 1000) {
                SetLastError("Could not find an unused project scene filename.");
                return false;
            }
        }
        if (!m_engine.GetWorld().Clear()) {
            SetLastError("Could not clear the current scene: " +
                         m_engine.GetWorld().GetLastError());
            return false;
        }
        auto& world = m_engine.GetWorld();
        world.set_scene_type(
            mode == SceneMode::TwoD
                ? World::scene_type::two_dimensional
                : World::scene_type::three_dimensional);
        const auto camera_entity = world.CreateEntity("Camera");
        auto& camera_transform = world.AddTransform(camera_entity);
        if (mode == SceneMode::ThreeD) {
            camera_transform.SetLocalPosition({0.0f, 0.0f, 8.0f});
        } else {
            camera_transform.SetLocalPosition({0.0f, 0.0f, 100.0f});
        }
        world.GetRegistry().Emplace<Graphics::camera_component>(camera_entity);
        const auto light_entity = world.CreateEntity("Light");
        world.AddTransform(light_entity);
        world.GetRegistry().Emplace<Graphics::light_component>(light_entity);
        m_scene_mode = mode;
        m_selected_entity = {};
        CreatePrimitive(mode, nullptr, false);
        if (!world.IsAlive(m_selected_entity)) {
            SetLastError("Could not create the default scene primitive.");
            return false;
        }
        m_script_engine.Shutdown();
        m_lua_available = InitializeScriptEngine();
        std::copy(new_scene_path.begin(), new_scene_path.end(), m_scene_path.begin());
        m_scene_path[new_scene_path.size()] = '\0';
        ResetHistory(false);
        m_dirty = true;
        PushOutput(mode == SceneMode::TwoD
            ? "Created a 2D scene with Camera, Light, and Quad."
            : "Created a 3D scene with Camera, Light, and Cube.");
        if (!m_lua_available) {
            SetLastError("Scene created, but Lua tools could not be reinitialized: " +
                         m_script_engine.GetLastError());
        } else {
            m_last_error.clear();
        }
        return true;
    }

    void Editor::PushOutput(std::string message)
    {
        constexpr std::size_t MaximumOutputLines = 100;
        if (m_output.size() == MaximumOutputLines) {
            m_output.erase(m_output.begin());
        }
        m_output.push_back(std::move(message));
    }

    void Editor::ReportLuaScriptErrors()
    {
        m_engine.GetWorld().GetRegistry().Each<LuaScriptComponent>(
            [this](ECS::Entity entity, LuaScriptComponent& component) {
                const auto entity_key =
                    (static_cast<std::uint64_t>(entity.generation) << 32) |
                    static_cast<std::uint64_t>(entity.index);
                if (!component.enabled) {
                    m_reported_lua_diagnostics.erase(entity_key);
                    return;
                }
                const auto error = m_script_engine.GetScriptError(entity);
                if (error.empty()) {
                    m_reported_lua_diagnostics.erase(entity_key);
                    return;
                }
                auto diagnostic = "Lua runtime: " + std::string{error};
                const auto previous =
                    m_reported_lua_diagnostics.find(entity_key);
                if (previous != m_reported_lua_diagnostics.end() &&
                    previous->second == diagnostic) {
                    return;
                }
                m_reported_lua_diagnostics.insert_or_assign(
                    entity_key, diagnostic);
                m_last_error = diagnostic;
                PushOutput(std::move(diagnostic));
            });
    }

    void Editor::SetLastError(std::string message)
    {
        m_last_error = std::move(message);
        PushOutput(m_last_error);
    }

    void Editor::MarkSceneChanged(std::uint64_t interaction_id)
    {
        m_dirty = true;
        if (m_play_session_active || !m_history) {
            return;
        }
        if (!CanUseHistory()) {
            m_history->Reset({});
            constexpr std::string_view message =
                "Undo history is disabled while the scene contains Physics bodies.";
            if (m_last_error != message) {
                SetLastError(std::string{message});
            }
            return;
        }

        Detail::EditorHistorySnapshot snapshot;
        std::string error;
        if (!CaptureHistorySnapshot(snapshot, error)) {
            m_history->Reset({});
            m_saved_scene_snapshot.clear();
            auto message =
                "Edit applied, but Undo history could not be updated: " + error;
            if (m_last_error != message) {
                SetLastError(std::move(message));
            }
            return;
        }
        if (!m_history->Record(std::move(snapshot), interaction_id, error)) {
            auto message = "Edit applied, but Undo history is unavailable: " + error;
            if (m_last_error != message) {
                SetLastError(std::move(message));
            }
        }
    }

    bool Editor::CaptureHistorySnapshot(
        Detail::EditorHistorySnapshot& snapshot, std::string& error) const
    {
        if (!SceneSerializer::Serialize(
                m_engine.GetWorld(), snapshot.scene, error)) {
            return false;
        }
        snapshot.selected_entity_index =
            Detail::EditorHistorySnapshot::NoSelection;
        const auto entities = m_engine.GetWorld().GetRegistry().GetAliveEntities();
        for (std::size_t index = 0; index < entities.size(); ++index) {
            if (entities[index] == m_selected_entity) {
                snapshot.selected_entity_index = index;
                break;
            }
        }
        return true;
    }

    void Editor::ResetHistory(bool mark_saved)
    {
        Detail::EditorHistorySnapshot snapshot;
        std::string error;
        if (!CaptureHistorySnapshot(snapshot, error)) {
            m_history->Reset({});
            m_saved_scene_snapshot.clear();
            SetLastError(
                "Undo history is unavailable for this scene: " + error);
            return;
        }
        m_history->Reset(std::move(snapshot));
        m_saved_scene_snapshot = mark_saved
            ? m_history->Current().scene
            : std::string{};
    }

    bool Editor::CanUseHistory() const noexcept
    {
        const auto& registry = m_engine.GetWorld().GetRegistry();
        return registry.ComponentPoolSize<RigidBody>() == 0 &&
               registry.ComponentPoolSize<RigidBody2D>() == 0;
    }

    bool Editor::RestoreHistoryState(bool redo)
    {
        if (!m_engine.IsPaused() || m_play_session_active) {
            SetLastError("Undo and redo are only available in edit mode.");
            return false;
        }
        if (!CanUseHistory()) {
            SetLastError(
                "Undo and redo are disabled while the scene contains Physics bodies.");
            return false;
        }

        Detail::EditorHistorySnapshot snapshot;
        const bool restored = redo
            ? m_history->Redo(snapshot)
            : m_history->Undo(snapshot);
        if (!restored) {
            return false;
        }
        std::string error;
        if (!SceneSerializer::Deserialize(
                m_engine.GetWorld(), snapshot.scene, error)) {
            Detail::EditorHistorySnapshot rollback;
            if (redo) {
                m_history->Undo(rollback);
            } else {
                m_history->Redo(rollback);
            }
            SetLastError("Could not restore edit history: " + error);
            return false;
        }
        m_scene_mode = m_engine.GetWorld().get_scene_type() ==
                World::scene_type::two_dimensional
            ? SceneMode::TwoD
            : SceneMode::ThreeD;

        m_last_error.clear();
        m_transform_dragging = false;
        m_entity_to_delete = {};
        m_entity_to_duplicate = {};
        const auto entities = m_engine.GetWorld().GetRegistry().GetAliveEntities();
        m_selected_entity =
            snapshot.selected_entity_index < entities.size()
            ? entities[snapshot.selected_entity_index]
            : ECS::Entity{};

        ResolveBuiltInMeshes();
        m_gltf_resolution_pending = true;
        m_obj_resolution_pending = true;
        m_sprite_resolution_pending = true;
        m_script_engine.Shutdown();
        m_lua_available = InitializeScriptEngine();
        ProcessPendingResources();
        m_dirty = m_history->Current().scene != m_saved_scene_snapshot;
        PushOutput(redo ? "Redid the last scene edit." : "Undid the last scene edit.");
        if (!m_lua_available) {
            SetLastError(
                "Scene history restored, but Lua tools could not be reinitialized: " +
                m_script_engine.GetLastError());
            return false;
        }
        return true;
    }

    void Editor::FinishHistoryInteraction()
    {
        if (m_history && !m_transform_dragging && ImGui::GetActiveID() == 0) {
            m_history->CommitPending();
        }
    }

    std::size_t Editor::GetVisibleRenderableCount()
    {
        auto& registry = m_engine.GetWorld().GetRegistry();
        std::size_t count = 0;
        if (m_scene_mode == SceneMode::TwoD) {
            registry.Each<Transform, Graphics::MeshRender2D>(
                [&count](ECS::Entity, Transform&, Graphics::MeshRender2D& mesh) {
                    count += mesh.visible ? 1 : 0;
                });
        } else {
            registry.Each<Transform, Graphics::MeshRender>(
                [&count](ECS::Entity, Transform&, Graphics::MeshRender& mesh) {
                    count += mesh.visible ? 1 : 0;
                });
        }
        return count;
    }

    Graphics::MeshHandle Editor::ResolveMeshAsset(
        std::string_view asset_id, SceneMode mode) const noexcept
    {
        const auto asset = std::find_if(
            BuiltinMeshAssets.begin(), BuiltinMeshAssets.end(),
            [asset_id, mode](const BuiltinMeshAsset& candidate) {
                return candidate.id == asset_id && candidate.mode == mode;
            });
        if (asset == BuiltinMeshAssets.end()) {
            return {};
        }
        return mode == SceneMode::TwoD ? m_builtin_2d_quad : m_builtin_3d_cube;
    }

    void Editor::ResolveBuiltInMeshes()
    {
        auto& world = m_engine.GetWorld();
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            if (auto* mesh_2d =
                    world.GetRegistry().TryGet<Graphics::MeshRender2D>(entity);
                mesh_2d) {
                mesh_2d->mesh = ResolveMeshAsset(mesh_2d->asset_id, SceneMode::TwoD);
            }

            if (auto* mesh_3d =
                    world.GetRegistry().TryGet<Graphics::MeshRender>(entity);
                mesh_3d) {
                mesh_3d->mesh = ResolveMeshAsset(mesh_3d->asset_id, SceneMode::ThreeD);
                if (mesh_3d->asset_id.starts_with(GltfAssetPrefix)) {
                    m_gltf_resolution_pending = true;
                } else if (mesh_3d->asset_id.starts_with("obj://")) {
                    m_obj_resolution_pending = true;
                }
            }
        }
    }

    bool Editor::ensure_builtin_meshes()
    {
        auto& renderer = m_engine.GetRenderer();
        if (!renderer.IsMeshValid(m_builtin_2d_quad)) {
            constexpr std::array<Graphics::Vertex2D, 6> quad_vertices{{
                {{-50.0f, -50.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
                {{50.0f, -50.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
                {{50.0f, 50.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
                {{-50.0f, -50.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
                {{50.0f, 50.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
                {{-50.0f, 50.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}}
            }};
            m_builtin_2d_quad = renderer.CreateMesh2D(quad_vertices);
        }
        if (!renderer.IsMeshValid(m_builtin_3d_cube)) {
            const auto cube_vertices = MakeCubeVertices();
            m_builtin_3d_cube = renderer.CreateMesh(cube_vertices);
        }
        if (!renderer.IsMeshValid(m_builtin_2d_quad) ||
            !renderer.IsMeshValid(m_builtin_3d_cube)) {
            SetLastError("Could not create editor primitive meshes: " +
                         renderer.GetLastError());
            return false;
        }
        return true;
    }

    bool Editor::CanRenderScene()
    {
        auto& registry = m_engine.GetWorld().GetRegistry();
        m_scene_asset_diagnostics.clear();
        const auto describe_unresolved_asset =
            [this](ECS::Entity entity, std::string_view kind,
                   const std::string& asset_id) {
                const auto name = m_engine.GetWorld().GetEntityName(entity);
                const std::string entity_label = name.empty()
                    ? "Entity " + std::to_string(entity.index)
                    : std::string{name} + " (Entity " +
                          std::to_string(entity.index) + ")";
                m_scene_asset_diagnostics.push_back(
                    entity_label + " [" + std::string{kind} + "]: " +
                    (asset_id.empty() ? "<missing asset ID>" : asset_id));
            };
        registry.Each<Transform, Graphics::MeshRender>(
            [&](ECS::Entity entity, Transform&, Graphics::MeshRender& mesh) {
                if (!m_engine.GetRenderer().IsMeshValid(mesh.mesh) ||
                    (mesh.texture &&
                     !m_engine.GetRenderer().IsTextureValid(mesh.texture))) {
                    describe_unresolved_asset(entity, "3D", mesh.asset_id);
                }
            });
        registry.Each<Transform, Graphics::MeshRender2D>(
            [&](ECS::Entity entity, Transform&, Graphics::MeshRender2D& mesh) {
                if (!m_engine.GetRenderer().IsMeshValid(mesh.mesh)) {
                    describe_unresolved_asset(entity, "2D", mesh.asset_id);
                } else if (!mesh.texture_asset_id.empty() &&
                           !m_engine.GetRenderer().IsTextureValid(mesh.texture)) {
                    describe_unresolved_asset(
                        entity, "Sprite texture", mesh.texture_asset_id);
                }
            });
        return m_scene_asset_diagnostics.empty();
    }

    Graphics::FrameResult Editor::BeginSceneFrame(
        const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback)
    {
        auto& registry = m_engine.GetWorld().GetRegistry();
        std::vector<Graphics::MeshRender*> masked_3d;
        std::vector<Graphics::MeshRender2D*> masked_2d;
        if (m_scene_mode == SceneMode::ThreeD) {
            registry.Each<Transform, Graphics::MeshRender>(
                [this, &masked_3d](
                    ECS::Entity, Transform&, Graphics::MeshRender& mesh) {
                    if (mesh.visible &&
                        (!m_engine.GetRenderer().IsMeshValid(mesh.mesh) ||
                         (mesh.texture &&
                          !m_engine.GetRenderer().IsTextureValid(
                              mesh.texture)))) {
                        masked_3d.push_back(&mesh);
                        mesh.visible = false;
                    }
                });
        } else {
            registry.Each<Transform, Graphics::MeshRender2D>(
                [this, &masked_2d](
                    ECS::Entity, Transform&, Graphics::MeshRender2D& mesh) {
                    if (mesh.visible &&
                        (!m_engine.GetRenderer().IsMeshValid(mesh.mesh) ||
                         (!mesh.texture_asset_id.empty() &&
                          !m_engine.GetRenderer().IsTextureValid(mesh.texture)))) {
                        masked_2d.push_back(&mesh);
                        mesh.visible = false;
                    }
                });
        }

        const auto frame_result = m_scene_mode == SceneMode::TwoD
            ? m_engine.BeginFrame2D(
                  m_view_projection, m_scene_viewport, pre_render_callback)
            : m_engine.BeginFrame(
                  m_view_projection, m_scene_viewport, pre_render_callback,
                  (m_game_view_active
                       ? m_game_camera_position
                       : m_3d_camera_target +
                      glm::vec3{
                          std::cos(m_3d_pitch) * std::sin(m_3d_yaw),
                          std::sin(m_3d_pitch),
                          std::cos(m_3d_pitch) * std::cos(m_3d_yaw)} *
                          m_3d_distance));
        for (auto* mesh : masked_3d) {
            mesh->visible = true;
        }
        for (auto* mesh : masked_2d) {
            mesh->visible = true;
        }
        return frame_result;
    }

    const Graphics::Viewport& Editor::GetSceneViewport() const noexcept
    {
        return m_scene_viewport;
    }

    const glm::mat4& Editor::GetViewProjection() const noexcept
    {
        return m_view_projection;
    }

    bool Editor::IsTwoDimensionalScene() const noexcept
    {
        return m_scene_mode == SceneMode::TwoD;
    }

    const std::string& Editor::GetLastError() const noexcept
    {
        return m_last_error;
    }

    const std::string& Editor::get_project_display_name() const noexcept
    {
        return m_project_display_name;
    }

    const std::filesystem::path& Editor::get_project_root() const noexcept
    {
        return m_project_root;
    }

    std::string_view Editor::get_scene_path() const noexcept
    {
        return m_scene_path.data();
    }

} // namespace Stratium::Editor
