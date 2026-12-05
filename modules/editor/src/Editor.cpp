#include "StratiumEngine/Editor/Editor.hpp"

#include "StratiumEngine/Core/SceneSerializer.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/OrthographicCamera.hpp"

#include "imgui.h"
#include "imgui_internal.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

namespace Stratium::Editor {
    namespace {

        constexpr std::string_view Builtin2DQuadAssetId =
            "stratium://primitives/quad-2d";
        constexpr std::string_view Builtin3DCubeAssetId =
            "stratium://primitives/cube-3d";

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

        void ApplyTheme(bool light)
        {
            auto& style = ImGui::GetStyle();
            style.WindowRounding = 7.0f;
            style.ChildRounding = 5.0f;
            style.FrameRounding = 4.0f;
            style.PopupRounding = 5.0f;
            style.ScrollbarRounding = 6.0f;
            style.GrabRounding = 4.0f;
            style.WindowPadding = {10.0f, 9.0f};
            style.FramePadding = {8.0f, 5.0f};
            style.ItemSpacing = {8.0f, 6.0f};
            style.WindowBorderSize = 1.0f;
            style.FrameBorderSize = 0.0f;

            ImVec4* colors = style.Colors;
            if (light) {
                ImGui::StyleColorsLight();
                colors[ImGuiCol_WindowBg] = {0.91f, 0.92f, 0.94f, 1.0f};
                colors[ImGuiCol_ChildBg] = {0.95f, 0.96f, 0.97f, 1.0f};
                colors[ImGuiCol_PopupBg] = {0.96f, 0.97f, 0.98f, 1.0f};
                colors[ImGuiCol_Border] = {0.78f, 0.80f, 0.83f, 0.75f};
                colors[ImGuiCol_FrameBg] = {0.86f, 0.88f, 0.90f, 1.0f};
                colors[ImGuiCol_FrameBgHovered] = {0.80f, 0.85f, 0.91f, 1.0f};
                colors[ImGuiCol_Header] = {0.30f, 0.47f, 0.68f, 0.25f};
                colors[ImGuiCol_HeaderHovered] = {0.30f, 0.47f, 0.68f, 0.40f};
                colors[ImGuiCol_HeaderActive] = {0.25f, 0.43f, 0.65f, 0.55f};
                colors[ImGuiCol_Button] = {0.30f, 0.47f, 0.68f, 0.82f};
                colors[ImGuiCol_ButtonHovered] = {0.25f, 0.42f, 0.64f, 1.0f};
                colors[ImGuiCol_ButtonActive] = {0.20f, 0.36f, 0.58f, 1.0f};
                colors[ImGuiCol_Tab] = {0.80f, 0.83f, 0.87f, 1.0f};
                colors[ImGuiCol_TabHovered] = {0.43f, 0.59f, 0.78f, 1.0f};
                colors[ImGuiCol_TabActive] = {0.94f, 0.95f, 0.97f, 1.0f};
            } else {
                ImGui::StyleColorsDark();
                colors[ImGuiCol_WindowBg] = {0.105f, 0.118f, 0.145f, 1.0f};
                colors[ImGuiCol_ChildBg] = {0.085f, 0.097f, 0.12f, 1.0f};
                colors[ImGuiCol_PopupBg] = {0.13f, 0.145f, 0.17f, 0.98f};
                colors[ImGuiCol_Border] = {0.24f, 0.26f, 0.30f, 0.70f};
                colors[ImGuiCol_FrameBg] = {0.17f, 0.19f, 0.22f, 1.0f};
                colors[ImGuiCol_FrameBgHovered] = {0.23f, 0.27f, 0.33f, 1.0f};
                colors[ImGuiCol_Header] = {0.25f, 0.39f, 0.57f, 0.45f};
                colors[ImGuiCol_HeaderHovered] = {0.28f, 0.45f, 0.66f, 0.68f};
                colors[ImGuiCol_HeaderActive] = {0.25f, 0.42f, 0.64f, 0.90f};
                colors[ImGuiCol_Button] = {0.23f, 0.38f, 0.58f, 0.85f};
                colors[ImGuiCol_ButtonHovered] = {0.28f, 0.46f, 0.68f, 1.0f};
                colors[ImGuiCol_ButtonActive] = {0.20f, 0.35f, 0.55f, 1.0f};
                colors[ImGuiCol_Tab] = {0.14f, 0.16f, 0.19f, 1.0f};
                colors[ImGuiCol_TabHovered] = {0.28f, 0.45f, 0.66f, 1.0f};
                colors[ImGuiCol_TabActive] = {0.20f, 0.23f, 0.28f, 1.0f};
            }
        }

    } // namespace

    Editor::Editor(Engine& engine, std::filesystem::path preferences_directory)
        : m_engine(engine),
          m_preferences_directory(std::move(preferences_directory))
    {
        constexpr char default_scene[] = "scene.stratium";
        std::copy(std::begin(default_scene), std::end(default_scene), m_scene_path.begin());
        constexpr char default_lua[] =
            "-- Create an entity and set its position:\n"
            "local entity = Stratium.create_entity()\n"
            "Stratium.set_position(entity, 0, 0, 0)";
        std::copy(std::begin(default_lua), std::end(default_lua), m_lua_source.begin());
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

        constexpr std::array<Graphics::Vertex2D, 6> quad_vertices{{
            {{-50.0f, -50.0f}, {0.30f, 0.72f, 0.90f, 1.0f}},
            {{50.0f, -50.0f}, {0.30f, 0.72f, 0.90f, 1.0f}},
            {{50.0f, 50.0f}, {0.30f, 0.72f, 0.90f, 1.0f}},
            {{-50.0f, -50.0f}, {0.30f, 0.72f, 0.90f, 1.0f}},
            {{50.0f, 50.0f}, {0.30f, 0.72f, 0.90f, 1.0f}},
            {{-50.0f, 50.0f}, {0.30f, 0.72f, 0.90f, 1.0f}}
        }};
        m_builtin_2d_quad = m_engine.GetRenderer().CreateMesh2D(quad_vertices);
        const auto cube_vertices = MakeCubeVertices();
        m_builtin_3d_cube = m_engine.GetRenderer().CreateMesh(cube_vertices);
        if (!m_builtin_2d_quad || !m_builtin_3d_cube) {
            SetLastError("Could not create editor primitive meshes: " +
                         m_engine.GetRenderer().GetLastError());
            return false;
        }

        m_layout_initialized =
            std::filesystem::exists(m_preferences_directory / "layout.ini", filesystem_error);
        if (filesystem_error) {
            SetLastError("Could not inspect editor layout preferences: " +
                         filesystem_error.message());
        }
        const auto theme_path = m_preferences_directory / "theme.ini";
        std::ifstream theme_file(theme_path);
        std::string theme;
        if (theme_file && std::getline(theme_file, theme)) {
            m_light_theme = theme == "light";
        }
        SetTheme(m_light_theme);
        m_lua_available = m_script_engine.Initialize(m_engine.GetWorld());
        if (!m_lua_available) {
            SetLastError("Could not initialize Lua tools: " +
                         m_script_engine.GetLastError());
        }
        std::error_code scene_error;
        const std::filesystem::path scene_path{m_scene_path.data()};
        if (std::filesystem::exists(scene_path, scene_error)) {
            if (scene_error) {
                SetLastError("Could not inspect startup scene: " +
                             scene_error.message());
            } else {
                LoadScene();
            }
        } else if (scene_error) {
            SetLastError("Could not inspect startup scene: " +
                         scene_error.message());
        }
        return true;
    }

    void Editor::Draw()
    {
        DrawMenuBar();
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
                center, ImGuiDir_Left, 0.21f, nullptr, &center);
            const ImGuiID right = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Right, 0.25f, nullptr, &center);
            const ImGuiID bottom = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Down, 0.24f, nullptr, &center);
            const ImGuiID top = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Up, 0.075f, nullptr, &center);
            ImGui::DockBuilderDockWindow("Hierarchy", left);
            ImGui::DockBuilderDockWindow("Inspector", right);
            ImGui::DockBuilderDockWindow("Content Browser", bottom);
            ImGui::DockBuilderDockWindow("Output", bottom);
            ImGui::DockBuilderDockWindow("Lua", bottom);
            ImGui::DockBuilderDockWindow("Toolbar", top);
            ImGui::DockBuilderDockWindow("Scene", center);
            ImGui::DockBuilderFinish(dockspace_id);
            m_layout_initialized = true;
        }

        DrawToolbar();
        DrawHierarchy();
        DrawInspector();
        DrawContentBrowser();
        DrawLuaConsole();
        DrawOutput();
        DrawSceneView();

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
            if (m_scene_mode == SceneMode::TwoD) {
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
    }

    void Editor::DrawMenuBar()
    {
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
        if (!ImGui::BeginMainMenuBar()) {
            return;
        }
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Scene")) {
                m_show_new_scene_confirmation = true;
                ImGui::OpenPopup("Create New Scene?");
            }
            if (ImGui::MenuItem("Save Scene", "Ctrl+S")) {
                SaveScene();
            }
            if (ImGui::MenuItem("Load Scene", "Ctrl+O")) {
                RequestLoadScene();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            bool light = m_light_theme;
            if (ImGui::MenuItem("Dark Theme", nullptr, !light)) {
                SetTheme(false);
            }
            if (ImGui::MenuItem("Light Theme", nullptr, light)) {
                SetTheme(true);
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            ImGui::TextUnformatted("Stratium Engine Editor");
            ImGui::TextUnformatted("2D / 3D scene tools");
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();

        if (m_show_new_scene_confirmation) {
            ImGui::SetNextWindowSize({360.0f, 0.0f});
            if (ImGui::BeginPopupModal(
                    "Create New Scene?", &m_show_new_scene_confirmation,
                    ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted(m_dirty
                    ? "The current scene has unsaved changes. Create a new scene?"
                    : "Create a new empty scene?");
                ImGui::Spacing();
                if (ImGui::Button("Create")) {
                    CreateNewScene();
                    m_show_new_scene_confirmation = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) {
                    m_show_new_scene_confirmation = false;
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
                    "The current scene has unsaved changes. Load the selected scene?");
                ImGui::Spacing();
                if (ImGui::Button("Load")) {
                    LoadScene();
                    m_show_load_scene_confirmation = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) {
                    m_show_load_scene_confirmation = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
    }

    void Editor::DrawToolbar()
    {
        ImGui::Begin("Toolbar");
        const bool paused = m_engine.IsPaused();
        if (ImGui::Button(paused ? "Play" : "Pause")) {
            if (!m_engine.SetPaused(!paused)) {
                SetLastError("Could not change simulation state: " +
                             m_engine.GetLastError());
            } else {
                PushOutput(paused ? "Simulation started." : "Simulation paused.");
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            SaveScene();
        }
        ImGui::SameLine();
        if (ImGui::Button("Load")) {
            RequestLoadScene();
        }
        ImGui::SameLine();
        if (ImGui::Button("Focus (F)")) {
            FrameSelection();
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(m_dirty ? "Unsaved changes" : "Saved");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100.0f);
        int mode = m_scene_mode == SceneMode::TwoD ? 0 : 1;
        const char* modes[] = {"2D Scene", "3D Scene"};
        if (ImGui::Combo("Mode", &mode, modes, 2)) {
            m_scene_mode = mode == 0 ? SceneMode::TwoD : SceneMode::ThreeD;
        }
        ImGui::SetNextItemWidth(260.0f);
        ImGui::InputText("Scene file", m_scene_path.data(), m_scene_path.size());
        ImGui::End();
    }

    void Editor::DrawHierarchy()
    {
        ImGui::Begin("Hierarchy");
        ImGui::BeginDisabled(!m_engine.IsPaused());
        if (ImGui::Button("+ Entity")) {
            const auto entity = m_engine.GetWorld().CreateEntity("Entity");
            m_engine.GetWorld().AddTransform(entity);
            m_selected_entity = entity;
            m_dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete") &&
            m_engine.GetWorld().IsAlive(m_selected_entity)) {
            m_entity_to_delete = m_selected_entity;
        }
        ImGui::EndDisabled();
        if (!m_engine.IsPaused()) {
            ImGui::TextDisabled("Pause simulation to edit the scene.");
        }
        ImGui::Separator();

        const auto entities = m_engine.GetWorld().GetRegistry().GetAliveEntities();
        for (const auto entity : entities) {
            const auto* transform = m_engine.GetWorld().TryGetTransform(entity);
            if (transform && transform->GetParent()) {
                continue;
            }
            DrawEntityNode(entity, entities);
        }
        if (m_entity_to_delete) {
            if (m_engine.GetWorld().DestroyEntity(m_entity_to_delete)) {
                m_selected_entity = {};
                m_dirty = true;
            } else {
                SetLastError("Could not delete the selected entity: " +
                             m_engine.GetWorld().GetLastError());
            }
            m_entity_to_delete = {};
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
                m_dirty = true;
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
                        m_dirty = true;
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
                        m_dirty = true;
                    } else {
                        SetLastError("Transform rotation must contain finite values.");
                    }
                }
                auto scale = transform->GetLocalScale();
                if (ImGui::DragFloat3("Scale", &scale.x, 0.05f)) {
                    if (std::isfinite(scale.x) && std::isfinite(scale.y) &&
                        std::isfinite(scale.z)) {
                        transform->SetLocalScale(scale);
                        m_dirty = true;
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
                            m_dirty = true;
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
                                m_dirty = true;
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
            m_dirty = true;
        }

        auto& registry = world.GetRegistry();
        if (world.TryGetTransform(m_selected_entity)) {
            ImGui::Separator();
            ImGui::TextDisabled("Add a built-in renderable");
            if (!registry.Has<Graphics::MeshRender2D>(m_selected_entity) &&
                ImGui::Button("Add 2D Quad")) {
                registry.Emplace<Graphics::MeshRender2D>(
                    m_selected_entity,
                    Graphics::MeshRender2D{
                        m_builtin_2d_quad,
                        0,
                        true,
                        std::string{Builtin2DQuadAssetId}});
                m_dirty = true;
            }
            if (!registry.Has<Graphics::MeshRender>(m_selected_entity)) {
                if (registry.Has<Graphics::MeshRender2D>(m_selected_entity)) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("Add 3D Cube")) {
                    registry.Emplace<Graphics::MeshRender>(
                        m_selected_entity,
                        Graphics::MeshRender{
                            m_builtin_3d_cube,
                            true,
                            std::string{Builtin3DCubeAssetId}});
                    m_dirty = true;
                }
            }
        }
        if (auto* mesh = registry.TryGet<Graphics::MeshRender>(m_selected_entity)) {
            bool remove_component = false;
            if (ImGui::CollapsingHeader("Mesh Render (3D)", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (ImGui::Checkbox("Visible##3d", &mesh->visible)) {
                    m_dirty = true;
                }
                ImGui::TextWrapped("Asset: %s", mesh->asset_id.c_str());
                remove_component = ImGui::Button("Remove##mesh3d");
            }
            if (remove_component) {
                registry.Remove<Graphics::MeshRender>(m_selected_entity);
                m_dirty = true;
            }
        }
        if (auto* mesh = registry.TryGet<Graphics::MeshRender2D>(m_selected_entity)) {
            bool remove_component = false;
            if (ImGui::CollapsingHeader("Mesh Render (2D)", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (ImGui::Checkbox("Visible##2d", &mesh->visible)) {
                    m_dirty = true;
                }
                int layer = mesh->layer;
                if (ImGui::InputInt("Layer", &layer)) {
                    mesh->layer = layer;
                    m_dirty = true;
                }
                ImGui::TextWrapped("Asset: %s", mesh->asset_id.c_str());
                remove_component = ImGui::Button("Remove##mesh2d");
            }
            if (remove_component) {
                registry.Remove<Graphics::MeshRender2D>(m_selected_entity);
                m_dirty = true;
            }
        }
        ImGui::EndDisabled();
        ImGui::End();
    }

    void Editor::DrawSceneView()
    {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.0f, 0.0f, 0.0f, 0.0f});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.0f, 0.0f, 0.0f, 0.0f});
        ImGui::SetNextWindowBgAlpha(0.0f);
        ImGui::Begin("Scene", nullptr, ImGuiWindowFlags_NoBackground);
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

            if (ImGui::IsWindowHovered()) {
                const ImGuiIO& io = ImGui::GetIO();
                if (m_scene_mode == SceneMode::TwoD) {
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
                } else {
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
            ImGui::SetCursorPos({12.0f, 12.0f});
            ImGui::TextColored({0.82f, 0.86f, 0.93f, 0.9f},
                               m_scene_mode == SceneMode::TwoD ? "2D Scene" : "3D Scene");
            ImGui::SameLine();
            ImGui::TextDisabled(
                m_scene_mode == SceneMode::TwoD
                    ? "Middle-drag: pan | Wheel: zoom"
                    : "Right-drag: orbit | Middle-drag: pan | Wheel: zoom");
            if (!m_engine.IsPaused()) {
                ImGui::SameLine();
                ImGui::TextColored({0.40f, 0.85f, 0.55f, 1.0f}, "RUNNING");
            }
            if (!CanRenderScene()) {
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8.0f);
                ImGui::TextColored(
                    {1.0f, 0.72f, 0.35f, 1.0f},
                    "This view has unresolved mesh references; preview is paused.");
            } else if (GetVisibleRenderableCount() == 0) {
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8.0f);
                ImGui::TextDisabled(
                    m_scene_mode == SceneMode::TwoD
                        ? "No visible 2D meshes. Create a Quad in the Content Browser."
                        : "No visible 3D meshes. Create a Cube in the Content Browser.");
            }
        } else {
            m_scene_viewport = {};
        }
        ImGui::EndChild();
        ImGui::End();
        ImGui::PopStyleColor(2);
    }

    void Editor::DrawContentBrowser()
    {
        ImGui::Begin("Content Browser");
        ImGui::TextUnformatted("Built-in primitives");
        ImGui::Separator();
        const bool can_edit = m_engine.IsPaused();
        ImGui::BeginDisabled(!can_edit);
        if (ImGui::Button("Create 2D Quad")) {
            CreatePrimitive(SceneMode::TwoD);
        }
        ImGui::SameLine();
        if (ImGui::Button("Create 3D Cube")) {
            CreatePrimitive(SceneMode::ThreeD);
        }
        ImGui::EndDisabled();
        if (!can_edit) {
            ImGui::TextDisabled("Pause simulation to create scene objects.");
        }
        ImGui::Separator();
        ImGui::TextWrapped(
            "Built-in primitive meshes are saved by stable asset ID and restored "
            "when the scene is loaded.");
        ImGui::TextDisabled(
            "External mesh import and asset catalog support are not implemented yet.");
        ImGui::End();
    }

    void Editor::DrawLuaConsole()
    {
        ImGui::Begin("Lua");
        ImGui::TextDisabled("Lua console (LuaJIT / Lua 5.4 compatible API)");
        ImGui::BeginDisabled(!m_engine.IsPaused() || !m_lua_available);
        ImGui::InputTextMultiline(
            "##LuaSource", m_lua_source.data(), m_lua_source.size(),
            {-FLT_MIN, 92.0f});
        if (ImGui::Button("Run Lua")) {
            if (!m_script_engine.Execute(m_lua_source.data(), "[editor console]")) {
                SetLastError("Lua error: " + m_script_engine.GetLastError());
            } else {
                m_dirty = true;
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

    void Editor::DrawOutput()
    {
        ImGui::Begin("Output");
        if (!m_last_error.empty()) {
            ImGui::TextColored({1.0f, 0.43f, 0.40f, 1.0f}, "%s",
                               m_last_error.c_str());
        }
        for (const auto& line : m_output) {
            ImGui::TextWrapped("%s", line.c_str());
        }
        if (m_output.empty() && m_last_error.empty()) {
            ImGui::TextDisabled("Editor messages and scene errors appear here.");
        }
        ImGui::End();
    }

    void Editor::SetTheme(bool light)
    {
        m_light_theme = light;
        ApplyTheme(light);
        m_engine.GetRenderer().SetClearColor(
            light ? glm::vec4{0.91f, 0.92f, 0.94f, 1.0f}
                  : glm::vec4{0.085f, 0.097f, 0.12f, 1.0f});
        const auto path = m_preferences_directory / "theme.ini";
        std::ofstream theme_file(path, std::ios::trunc);
        if (!theme_file) {
            SetLastError("Could not save editor theme preference: " + path.string());
            return;
        }
        theme_file << (light ? "light\n" : "dark\n");
        if (!theme_file) {
            SetLastError("Could not write editor theme preference: " + path.string());
            return;
        }
        m_last_error.clear();
    }

    void Editor::CreatePrimitive(SceneMode mode)
    {
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before creating scene objects.");
            return;
        }

        auto& world = m_engine.GetWorld();
        const bool is_2d = mode == SceneMode::TwoD;
        const std::string name = is_2d ? "Quad" : "Cube";
        const auto entity = world.CreateEntity(name);
        auto& transform = world.AddTransform(entity);
        glm::vec3 position = is_2d
            ? glm::vec3{m_2d_camera_position, 0.0f}
            : m_3d_camera_target;
        if (world.IsAlive(m_selected_entity)) {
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
                    m_builtin_2d_quad,
                    0,
                    true,
                    std::string{Builtin2DQuadAssetId}});
        } else {
            world.GetRegistry().Emplace<Graphics::MeshRender>(
                entity,
                Graphics::MeshRender{
                    m_builtin_3d_cube,
                    true,
                    std::string{Builtin3DCubeAssetId}});
        }
        m_selected_entity = entity;
        m_scene_mode = mode;
        m_dirty = true;
        PushOutput("Created built-in " + name + ".");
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

    void Editor::RequestLoadScene()
    {
        if (m_dirty) {
            m_show_load_scene_confirmation = true;
            ImGui::OpenPopup("Load Scene and Discard Changes?");
        } else {
            LoadScene();
        }
    }

    void Editor::LoadScene()
    {
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before loading a scene.");
            return;
        }
        std::string error;
        const std::filesystem::path path{m_scene_path.data()};
        if (!SceneSerializer::Load(m_engine.GetWorld(), path, error)) {
            SetLastError("Could not load scene: " + error);
            return;
        }
        ResolveBuiltInMeshes();
        bool has_2d_mesh = false;
        bool has_3d_mesh = false;
        auto& registry = m_engine.GetWorld().GetRegistry();
        registry.Each<Transform, Graphics::MeshRender2D>(
            [&has_2d_mesh](ECS::Entity, Transform&, Graphics::MeshRender2D& mesh) {
                has_2d_mesh = has_2d_mesh || mesh.visible;
            });
        registry.Each<Transform, Graphics::MeshRender>(
            [&has_3d_mesh](ECS::Entity, Transform&, Graphics::MeshRender& mesh) {
                has_3d_mesh = has_3d_mesh || mesh.visible;
            });
        if (has_3d_mesh && !has_2d_mesh) {
            m_scene_mode = SceneMode::ThreeD;
        } else if (has_2d_mesh && !has_3d_mesh) {
            m_scene_mode = SceneMode::TwoD;
        }
        m_script_engine.Shutdown();
        m_lua_available = m_script_engine.Initialize(m_engine.GetWorld());
        const auto loaded_entities = m_engine.GetWorld().GetRegistry().GetAliveEntities();
        m_selected_entity = loaded_entities.empty() ? ECS::Entity{} : loaded_entities.front();
        m_dirty = false;
        PushOutput("Loaded scene: " + path.string());
        if (!m_lua_available) {
            SetLastError("Scene loaded, but Lua tools could not be reinitialized: " +
                         m_script_engine.GetLastError());
        } else {
            m_last_error.clear();
        }
    }

    void Editor::SaveScene()
    {
        std::string error;
        const std::filesystem::path path{m_scene_path.data()};
        if (!SceneSerializer::Save(m_engine.GetWorld(), path, error)) {
            SetLastError("Could not save scene: " + error);
            return;
        }
        m_dirty = false;
        m_last_error.clear();
        PushOutput("Saved scene: " + path.string());
    }

    void Editor::CreateNewScene()
    {
        if (!m_engine.IsPaused()) {
            SetLastError("Pause simulation before creating a new scene.");
            return;
        }
        if (!m_engine.GetWorld().Clear()) {
            SetLastError("Could not clear the current scene: " +
                         m_engine.GetWorld().GetLastError());
            return;
        }
        m_script_engine.Shutdown();
        m_lua_available = m_script_engine.Initialize(m_engine.GetWorld());
        m_selected_entity = {};
        m_dirty = false;
        PushOutput("Created a new empty scene.");
        if (!m_lua_available) {
            SetLastError("Scene created, but Lua tools could not be reinitialized: " +
                         m_script_engine.GetLastError());
        } else {
            m_last_error.clear();
        }
    }

    void Editor::PushOutput(std::string message)
    {
        constexpr std::size_t MaximumOutputLines = 100;
        if (m_output.size() == MaximumOutputLines) {
            m_output.erase(m_output.begin());
        }
        m_output.push_back(std::move(message));
    }

    void Editor::SetLastError(std::string message)
    {
        m_last_error = std::move(message);
        PushOutput(m_last_error);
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

    void Editor::ResolveBuiltInMeshes()
    {
        auto& world = m_engine.GetWorld();
        for (const auto entity : world.GetRegistry().GetAliveEntities()) {
            if (auto* mesh_2d =
                    world.GetRegistry().TryGet<Graphics::MeshRender2D>(entity);
                mesh_2d && mesh_2d->asset_id == Builtin2DQuadAssetId) {
                mesh_2d->mesh = m_builtin_2d_quad;
            }
            if (auto* mesh_3d =
                    world.GetRegistry().TryGet<Graphics::MeshRender>(entity);
                mesh_3d && mesh_3d->asset_id == Builtin3DCubeAssetId) {
                mesh_3d->mesh = m_builtin_3d_cube;
            }
        }
    }

    bool Editor::CanRenderScene() const
    {
        auto& registry = m_engine.GetWorld().GetRegistry();
        bool can_render = true;
        if (m_scene_mode == SceneMode::ThreeD) {
            registry.Each<Transform, Graphics::MeshRender>(
                [&](ECS::Entity, Transform&, Graphics::MeshRender& mesh) {
                    if (mesh.visible && !m_engine.GetRenderer().IsMeshValid(mesh.mesh)) {
                        can_render = false;
                    }
                });
        } else {
            registry.Each<Transform, Graphics::MeshRender2D>(
                [&](ECS::Entity, Transform&, Graphics::MeshRender2D& mesh) {
                    if (mesh.visible && !m_engine.GetRenderer().IsMeshValid(mesh.mesh)) {
                        can_render = false;
                    }
                });
        }
        return can_render;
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

} // namespace Stratium::Editor
