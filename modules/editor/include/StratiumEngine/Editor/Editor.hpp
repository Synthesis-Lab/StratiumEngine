#pragma once

#include "StratiumEngine/Core/Engine.hpp"
#include "StratiumEngine/Graphics/Renderer.hpp"
#include "StratiumEngine/Graphics/SpriteSheet.hpp"
#include "StratiumEngine/FileSystem/FileSystem.hpp"
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct ImDrawList;
struct ImFont;

namespace Stratium::Editor {

    namespace Detail {
        class EditorAssetCatalog;
        class EditorHistory;
        struct EditorHistorySnapshot;
        struct EditorIntegrationTestAccess;
    }

    class Editor {
    public:
        enum class SceneMode {
            TwoD,
            ThreeD
        };

        enum class TransformTool {
            Translate,
            Rotate,
            Scale
        };

        enum class ThemePreference {
            System,
            Dark,
            Light
        };

        enum class FileOperation {
            None,
            CreateFile,
            CreateDirectory,
            Rename
        };

        Editor(
            Engine& engine, std::filesystem::path preferences_directory,
            std::filesystem::path project_root = {},
            std::string project_display_name = {},
            ImFont* mono_editor_font = nullptr);
        ~Editor();

        bool Initialize();
        void Shutdown();
        void Draw();
        void ProcessPendingResources();
        void FixedUpdateScripts(float delta_seconds);
        void UpdateScripts(float delta_seconds);
        void SetBrandingTexture(
            SDL_GPUTexture* texture, std::uint32_t width,
            std::uint32_t height) noexcept;

        const Graphics::Viewport& GetSceneViewport() const noexcept;
        const glm::mat4& GetViewProjection() const noexcept;
        bool IsTwoDimensionalScene() const noexcept;
        bool CanRenderScene();
        Graphics::FrameResult BeginSceneFrame(
            const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback);
        const std::string& GetLastError() const noexcept;
        const std::string& get_project_display_name() const noexcept;
        const std::filesystem::path& get_project_root() const noexcept;
        std::string_view get_scene_path() const noexcept;

    private:
        friend struct Detail::EditorIntegrationTestAccess;

        void DrawMenuBar();
        void DrawToolbar();
        void DrawHierarchy();
        void DrawEntityNode(ECS::Entity entity, const std::vector<ECS::Entity>& entities);
        void DrawInspector();
        void DrawSceneView();
        void DrawGameView();
        void DrawFileSystem();
        void DrawAudio();
        void DrawLuaConsole();
        void DrawDebugger();
        void SetTheme(ThemePreference preference);
        void initialize_theme();
        void UpdateUIScaleAnimation();
        bool save_ui_scale_preference(float scale, std::string& error);
        bool InitializeScriptEngine();
        void ReportLuaScriptErrors();
        bool StartPlaySession();
        bool StopPlaySession();
        bool ConfirmNewScene(bool save_current_scene);
        bool ConfirmLoadScene(bool save_current_scene);
        void CancelNewSceneConfirmation();
        void CancelLoadSceneConfirmation();
        void DuplicateSelectedEntity();
        void CreateLuaScriptAsset();
        void RunSelectedLuaAsset();
        bool OpenSelectedLuaAsset();
        bool ConfigureVisualStudioCodeIntegration(std::string& error);
        bool PlaySelectedAudioPreview();
        bool StopAudioPreview();
        void CreateSpriteFromSelectedAsset();
        void QueueSpriteFromAsset(
            std::string asset_path, const glm::vec3& placement_position);
        void QueueGltfFromAsset(
            std::string asset_path, const glm::vec3& placement_position);
        void QueueObjFromAsset(
            std::string asset_path, const glm::vec3& placement_position);
        bool LoadGltfAsset(std::string_view asset_path);
        bool LoadObjAsset(std::string_view asset_path);
        void CreateEntitiesFromGltfAsset(
            std::string_view asset_path, const glm::vec3& placement_position);
        void CreateEntitiesFromObjAsset(
            std::string_view asset_path, const glm::vec3& placement_position);
        void ResolveGltfMeshes();
        void ResolveObjMeshes();
        void InspectSelectedAsset();
        Graphics::TextureHandle LoadSpriteTexture(
            std::string_view asset_path);
        bool LoadSpriteSheet(
            std::string_view texture_asset_path,
            Graphics::SpriteSheet& sheet, bool& exists,
            std::string& error) const;
        void ResolveSpriteTextures();
        void CreatePrimitive(
            SceneMode mode, const glm::vec3* placement_position = nullptr,
            bool record_history = true);
        void DrawTransformGizmo(
            ImDrawList* draw_list, const glm::vec2& viewport_position,
            const glm::vec2& viewport_size);
        bool ProjectWorldPoint(
            const glm::vec3& world_position, const glm::vec2& viewport_position,
            const glm::vec2& viewport_size, glm::vec2& screen_position) const;
        Graphics::MeshHandle ResolveMeshAsset(
            std::string_view asset_id, SceneMode mode) const noexcept;
        void FrameSelection();
        void RequestLoadScene(std::filesystem::path path = {});
        bool LoadScene(const std::filesystem::path& path = {});
        bool SaveScene();
        bool CreateNewScene(SceneMode mode);
        bool LoadProjectSettings();
        bool SaveProjectSettings(std::string_view startup_scene);
        bool InitializeEditorFont(std::string& error);
        bool ResolveEditorFontPath(
            std::string_view relative_path,
            std::filesystem::path& absolute_path,
            std::string& normalized_relative_path) const;
        bool ApplyEditorFont(
            std::string_view relative_path, std::string& error);
        void QueueEditorFontChange(std::string asset_path);
        bool SetEditorFont(std::string_view relative_path);
        bool ResetEditorFont();
        void ReleaseCustomEditorFont();
        void LoadMSAAPreference();
        bool SaveMSAAPreference(std::uint32_t sample_count, std::string& error);
        bool SetMSAASampleCount(SDL_GPUSampleCount sample_count);
        void RefreshAssetCatalog();
        bool ResolveScenePath(
            std::string_view relative_path,
            std::filesystem::path& absolute_path,
            std::string& normalized_relative_path) const;
        void PushOutput(std::string message);
        void SetLastError(std::string message);
        void MarkSceneChanged(std::uint64_t interaction_id = 0);
        bool CaptureHistorySnapshot(
            Detail::EditorHistorySnapshot& snapshot,
            std::string& error) const;
        void ResetHistory(bool mark_saved);
        bool CanUseHistory() const noexcept;
        bool RestoreHistoryState(bool redo);
        void FinishHistoryInteraction();
        std::size_t GetVisibleRenderableCount();

        Engine& m_engine;
        std::filesystem::path m_preferences_directory;
        std::filesystem::path m_project_root;
        std::filesystem::path m_asset_root;
        std::filesystem::path m_asset_directory;
        FileSystem::file_system m_file_system;
        std::filesystem::path m_selected_asset_path;
        std::string m_audio_preview_path;
        std::string m_project_display_name;
        std::string m_editor_font_asset;
        std::vector<std::byte> m_custom_editor_font_data;
        std::string m_last_reported_script_error;
        std::unordered_map<std::uint64_t, std::string> m_reported_lua_diagnostics;
        std::string m_font_asset_error;
        std::string m_pending_editor_font_asset;
        Audio::SoundHandle m_audio_preview_sound;
        float m_audio_preview_volume = 1.0f;
        std::string m_pending_sprite_asset_path;
        std::string m_pending_gltf_asset_path;
        glm::vec3 m_pending_gltf_position{0.0f};
        std::string m_pending_obj_asset_path;
        glm::vec3 m_pending_obj_position{0.0f};
        std::string m_asset_inspection_summary;
        std::string m_asset_inspection_error;
        glm::vec3 m_pending_sprite_position{0.0f};
        std::string m_pending_scene_path;
        std::string m_asset_browser_error;
        std::string m_file_operation_error;
        std::vector<std::string> m_scene_asset_diagnostics;
        std::filesystem::path m_file_clipboard_path;
        std::array<char, 256> m_file_operation_name{};
        std::string m_play_snapshot;
        std::unordered_map<std::string, Graphics::TextureHandle> m_sprite_textures;
        std::unordered_map<std::string, Graphics::MeshHandle> m_gltf_meshes;
        std::unordered_map<std::string, Graphics::MeshHandle> m_obj_meshes;
        std::unordered_map<std::string, Graphics::TextureHandle> m_gltf_textures;
        std::unordered_map<std::string, Graphics::TextureHandle>
            m_gltf_mesh_textures;
        std::unordered_map<std::string, bool> m_gltf_mesh_alpha_blending;
        std::unordered_map<std::string, bool> m_obj_mesh_alpha_blending;
        std::vector<std::string> m_loaded_gltf_assets;
        std::vector<std::string> m_loaded_obj_assets;
        ECS::Entity m_selected_entity;
        ECS::Entity m_entity_to_delete;
        ECS::Entity m_entity_to_duplicate;
        std::array<char, 512> m_scene_path{};
        std::array<char, 2048> m_lua_source{};
        std::vector<std::string> m_output;
        std::unique_ptr<Detail::EditorAssetCatalog> m_asset_catalog;
        std::unique_ptr<Detail::EditorHistory> m_history;
        std::string m_asset_catalog_error;
        std::string m_msaa_error;
        std::string m_saved_scene_snapshot;
        Scripting::ScriptEngine m_script_engine;
        Graphics::Viewport m_scene_viewport;
        glm::mat4 m_view_projection{1.0f};
        glm::vec2 m_2d_camera_position{0.0f};
        glm::vec3 m_3d_camera_target{0.0f};
        glm::vec3 m_game_camera_position{0.0f};
        std::string m_last_error;
        float m_2d_zoom = 1.0f;
        float m_3d_yaw = 0.65f;
        float m_3d_pitch = 0.35f;
        float m_3d_distance = 8.0f;
        bool m_dirty = false;
        bool m_light_theme = false;
        bool m_theme_initialized = false;
        bool m_play_session_active = false;
        bool m_play_saved_dirty = false;
        bool m_show_new_scene_confirmation = false;
        bool m_open_new_scene_popup_pending = false;
        bool m_show_file_delete_confirmation = false;
        bool m_open_file_delete_popup_pending = false;
        bool m_file_clipboard_cut = false;
        bool m_game_view_active = false;
        bool m_show_load_scene_confirmation = false;
        bool m_layout_initialized = false;
        bool m_lua_available = false;
        bool m_snap_enabled = false;
        bool m_sprite_resolution_pending = false;
        bool m_gltf_resolution_pending = false;
        bool m_obj_resolution_pending = false;
        bool m_editor_font_change_pending = false;
        bool m_transform_dragging = false;
        ThemePreference m_theme_preference = ThemePreference::System;
        SceneMode m_play_saved_scene_mode = SceneMode::TwoD;
        int m_transform_drag_axis = -1;
        TransformTool m_transform_tool = TransformTool::Translate;
        glm::vec3 m_transform_drag_start_position{0.0f};
        glm::vec3 m_transform_drag_start_scale{1.0f};
        glm::vec3 m_transform_drag_world_axis{0.0f};
        glm::vec2 m_transform_drag_screen_direction{0.0f};
        glm::quat m_transform_drag_start_rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec2 m_transform_drag_start_mouse{0.0f};
        float m_transform_gizmo_world_length = 1.5f;
        float m_transform_drag_screen_length = 1.0f;
        float m_ui_scale = 1.0f;
        float m_rendered_ui_scale = 1.0f;
        Graphics::MeshHandle m_builtin_2d_quad;
        Graphics::MeshHandle m_builtin_3d_cube;
        SDL_GPUTexture* m_branding_texture = nullptr;
        std::uint32_t m_branding_texture_width = 0;
        std::uint32_t m_branding_texture_height = 0;
        ImFont* m_default_editor_font = nullptr;
        ImFont* m_custom_editor_font = nullptr;
        ImFont* m_mono_editor_font = nullptr;
        SceneMode m_scene_mode = SceneMode::TwoD;
        SceneMode m_pending_new_scene_mode = SceneMode::TwoD;
        FileOperation m_file_operation = FileOperation::None;

        void ResolveBuiltInMeshes();
        bool ensure_builtin_meshes();
    };

} // namespace Stratium::Editor
