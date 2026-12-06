#pragma once

#include "StratiumEngine/Core/Engine.hpp"
#include "StratiumEngine/Graphics/Renderer.hpp"
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include <array>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Stratium::Editor {

    class Editor {
    public:
        enum class SceneMode {
            TwoD,
            ThreeD
        };

        Editor(Engine& engine, std::filesystem::path preferences_directory);

        bool Initialize();
        void Draw();

        const Graphics::Viewport& GetSceneViewport() const noexcept;
        const glm::mat4& GetViewProjection() const noexcept;
        bool IsTwoDimensionalScene() const noexcept;
        bool CanRenderScene();
        Graphics::FrameResult BeginSceneFrame(
            const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback);
        const std::string& GetLastError() const noexcept;

    private:
        void DrawMenuBar();
        void DrawToolbar();
        void DrawHierarchy();
        void DrawEntityNode(ECS::Entity entity, const std::vector<ECS::Entity>& entities);
        void DrawInspector();
        void DrawSceneView();
        void DrawContentBrowser();
        void DrawLuaConsole();
        void DrawOutput();
        void SetTheme(bool light);
        bool OpenInVSCode(const std::filesystem::path& path);
        void DuplicateSelectedEntity();
        void CreatePrimitive(SceneMode mode);
        Graphics::MeshHandle ResolveMeshAsset(
            std::string_view asset_id, SceneMode mode) const noexcept;
        void FrameSelection();
        void RequestLoadScene();
        bool LoadScene();
        bool SaveScene();
        bool CreateNewScene();
        void PushOutput(std::string message);
        void SetLastError(std::string message);
        std::size_t GetVisibleRenderableCount();

        Engine& m_engine;
        std::filesystem::path m_preferences_directory;
        std::filesystem::path m_project_root;
        std::filesystem::path m_asset_directory;
        std::filesystem::path m_selected_asset_path;
        std::string m_asset_browser_error;
        std::vector<std::string> m_scene_asset_diagnostics;
        ECS::Entity m_selected_entity;
        ECS::Entity m_entity_to_delete;
        ECS::Entity m_entity_to_duplicate;
        std::array<char, 512> m_scene_path{};
        std::array<char, 2048> m_lua_source{};
        std::vector<std::string> m_output;
        Scripting::ScriptEngine m_script_engine;
        Graphics::Viewport m_scene_viewport;
        glm::mat4 m_view_projection{1.0f};
        glm::vec2 m_2d_camera_position{0.0f};
        glm::vec3 m_3d_camera_target{0.0f};
        std::string m_last_error;
        float m_2d_zoom = 1.0f;
        float m_3d_yaw = 0.65f;
        float m_3d_pitch = 0.35f;
        float m_3d_distance = 8.0f;
        bool m_dirty = false;
        bool m_light_theme = false;
        bool m_show_new_scene_confirmation = false;
        bool m_show_load_scene_confirmation = false;
        bool m_layout_initialized = false;
        bool m_lua_available = false;
        Graphics::MeshHandle m_builtin_2d_quad;
        Graphics::MeshHandle m_builtin_3d_cube;
        SceneMode m_scene_mode = SceneMode::TwoD;

        void ResolveBuiltInMeshes();
    };

} // namespace Stratium::Editor
