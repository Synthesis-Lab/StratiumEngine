#include "StratiumEngine/Core/Engine.hpp"
#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"
#include "StratiumEngine/Graphics/SpriteSheet.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Stratium {
    namespace {

        void ApplySceneLight(
            World& world, Graphics::MeshDraw3DParameters& parameters)
        {
            bool light_found = false;
            world.GetRegistry().Each<Transform, Graphics::light_component>(
                [&parameters, &light_found](
                    ECS::Entity, Transform& transform,
                    Graphics::light_component& light) {
                    if (light_found || !light.enabled) {
                        return;
                    }
                    const auto& world_matrix = transform.GetWorldMatrix();
                    parameters.light_type =
                        light.type == Graphics::light_type::point
                            ? 1u
                            : 0u;
                    parameters.light_position = glm::vec3{world_matrix[3]};
                    parameters.light_direction = -glm::normalize(glm::vec3{
                        world_matrix *
                        glm::vec4{0.0f, 0.0f, -1.0f, 0.0f}});
                    parameters.light_color = light.color;
                    parameters.light_intensity = light.intensity;
                    light_found = true;
                });
        }

    } // namespace

    bool Engine::Initialize(
        const Graphics::RendererConfig& renderer_config,
        const EngineTimingConfig& timing_config,
        const Assets::AssetManagerConfig& assets_config)
    {
        if (!m_clock.Configure(timing_config)) {
            m_last_error = "Engine timing configuration contains invalid values.";
            return false;
        }

        m_input.Reset();
        m_quit_requested = false;
        m_paused = false;
        m_last_error.clear();
        if (!m_assets.Initialize(assets_config)) {
            m_last_error = m_assets.GetLastError();
            return false;
        }
        if (!m_audio.Initialize()) {
            m_last_error = m_audio.GetLastError();
            m_assets.Shutdown();
            return false;
        }
        Physics::PhysicsConfig physics_config;
        physics_config.fixed_timestep = timing_config.fixed_timestep;
        if (!m_physics.Initialize(physics_config)) {
            m_last_error = m_physics.GetLastError();
            m_audio.Shutdown();
            m_assets.Shutdown();
            return false;
        }
        Physics::Physics2DConfig physics_2d_config;
        physics_2d_config.fixed_timestep = timing_config.fixed_timestep;
        if (!m_physics_2d.Initialize(physics_2d_config)) {
            m_last_error = m_physics_2d.GetLastError();
            m_physics.Shutdown();
            m_audio.Shutdown();
            m_assets.Shutdown();
            return false;
        }
        if (!m_renderer.Initialize(renderer_config)) {
            m_last_error = m_renderer.GetLastError();
            m_physics_2d.Shutdown();
            m_physics.Shutdown();
            m_audio.Shutdown();
            m_assets.Shutdown();
            return false;
        }
        if (!m_world.AttachPhysicsWorld(m_physics)) {
            m_last_error = m_world.GetLastError();
            m_renderer.Shutdown();
            m_physics_2d.Shutdown();
            m_physics.Shutdown();
            m_audio.Shutdown();
            m_assets.Shutdown();
            return false;
        }
        if (!m_world.AttachPhysics2DWorld(m_physics_2d)) {
            m_last_error = m_world.GetLastError();
            m_world.DetachPhysicsWorld();
            m_renderer.Shutdown();
            m_physics_2d.Shutdown();
            m_physics.Shutdown();
            m_audio.Shutdown();
            m_assets.Shutdown();
            return false;
        }
        m_clock.Reset();
        m_last_counter = SDL_GetPerformanceCounter();
        return true;
    }

    bool Engine::Tick(const TickCallbacks& callbacks, EngineTiming* timing)
    {
        if (!IsInitialized()) {
            m_last_error = "Engine must be initialized before ticking.";
            return false;
        }

        const auto counter = SDL_GetPerformanceCounter();
        const auto frequency = SDL_GetPerformanceFrequency();
        if (frequency == 0 || counter < m_last_counter) {
            m_last_error = "Engine performance timer returned an invalid counter.";
            return false;
        }

        const auto elapsed_ticks = counter - m_last_counter;
        m_last_counter = counter;
        const auto elapsed_seconds =
            static_cast<double>(elapsed_ticks) / static_cast<double>(frequency);
        return Tick(static_cast<float>(elapsed_seconds), callbacks, timing);
    }

    bool Engine::Tick(
        float elapsed_seconds,
        const TickCallbacks& callbacks,
        EngineTiming* timing)
    {
        if (!IsInitialized()) {
            m_last_error = "Engine must be initialized before ticking.";
            return false;
        }

        EngineTiming current_timing;
        if (!m_clock.Advance(elapsed_seconds, current_timing)) {
            m_last_error = "Engine elapsed time must be finite and non-negative.";
            return false;
        }
        if (m_paused) {
            m_clock.Reset();
            current_timing.fixed_steps = 0;
            current_timing.interpolation_alpha = 0.0f;
            if (timing) {
                *timing = current_timing;
            }
            if (!m_world.UpdateTransforms()) {
                m_last_error = "World transform hierarchy could not be updated.";
                return false;
            }
            m_last_error.clear();
            return true;
        }

        if (timing) {
            *timing = current_timing;
        }

        for (std::uint32_t step = 0; step < current_timing.fixed_steps; ++step) {
            if (callbacks.fixed_update) {
                callbacks.fixed_update(m_world, current_timing.fixed_timestep);
            }
            if (!StepPhysics(current_timing.fixed_timestep)) {
                return false;
            }
        }

        if (callbacks.update) {
            callbacks.update(m_world, current_timing.frame_delta_seconds);
        }
        m_world.GetRegistry().Each<Graphics::SpriteSheet>(
            [delta = current_timing.frame_delta_seconds](
                ECS::Entity, Graphics::SpriteSheet& sheet) {
                sheet.Advance(delta);
            });
        if (!m_world.UpdateTransforms()) {
            m_last_error = "World transform hierarchy could not be updated.";
            return false;
        }

        m_last_error.clear();
        return true;
    }

    bool Engine::PollEvents(
        const std::function<void(const SDL_Event&)>& event_callback)
    {
        if (!IsInitialized()) {
            return false;
        }

        m_input.BeginFrame();
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            m_input.ProcessEvent(event);
            if (event_callback) {
                event_callback(event);
            }
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                 event.window.windowID == m_renderer.GetWindowID())) {
                m_quit_requested = true;
            }
        }
        return true;
    }

    Graphics::FrameResult Engine::BeginFrame()
    {
        const auto frame_result = m_renderer.BeginFrame();
        if (frame_result != Graphics::FrameResult::Ready) {
            return frame_result;
        }
        m_last_error.clear();

        if (!m_world.UpdateTransforms()) {
            m_last_error = "World transform hierarchy could not be updated.";
            m_renderer.EndFrame();
            return Graphics::FrameResult::Error;
        }

        struct DrawItem {
            Graphics::MeshHandle mesh;
            Graphics::TextureHandle texture;
            glm::mat4 model;
            bool alpha_blended;
        };
        std::vector<DrawItem> draw_items;
        m_world.GetRegistry().Each<Transform, Graphics::MeshRender>(
            [&draw_items](
                ECS::Entity,
                Transform& transform,
                Graphics::MeshRender& mesh_render) {
                if (!mesh_render.visible) {
                    return;
                }
                draw_items.push_back({
                    mesh_render.mesh, mesh_render.texture,
                    transform.GetWorldMatrix(), mesh_render.alpha_blended});
            });

        std::stable_sort(
            draw_items.begin(), draw_items.end(),
            [](const DrawItem& left, const DrawItem& right) {
                return left.alpha_blended < right.alpha_blended;
            });
        Graphics::MeshDraw3DParameters scene_parameters;
        ApplySceneLight(m_world, scene_parameters);
        for (const auto& item : draw_items) {
            auto parameters = scene_parameters;
            parameters.model = item.model;
            parameters.model_view_projection = item.model;
            parameters.alpha_blended = item.alpha_blended;
            const bool mesh_draw_succeeded = item.texture
                ? m_renderer.DrawMesh(
                      item.mesh, item.texture, parameters)
                : m_renderer.DrawMesh(
                      item.mesh, parameters);
            if (!mesh_draw_succeeded) {
                m_last_error = m_renderer.GetLastError();
                m_renderer.EndFrame();
                return Graphics::FrameResult::Error;
            }
        }
        return frame_result;
    }

    Graphics::FrameResult Engine::BeginFrame(
        const glm::mat4& view_projection,
        const Graphics::Viewport& viewport)
    {
        return BeginFrame(view_projection, viewport, {});
    }

    Graphics::FrameResult Engine::BeginFrame(
        const glm::mat4& view_projection,
        const Graphics::Viewport& viewport,
        const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback)
    {
        return BeginFrame(
            view_projection, viewport, pre_render_callback,
            glm::vec3{0.0f, 0.0f, 3.0f});
    }

    Graphics::FrameResult Engine::BeginFrame(
        const glm::mat4& view_projection,
        const Graphics::Viewport& viewport,
        const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback,
        const glm::vec3& camera_position)
    {
        const auto frame_result = m_renderer.BeginFrame(pre_render_callback);
        if (frame_result != Graphics::FrameResult::Ready) {
            return frame_result;
        }
        if (!m_renderer.SetViewport(viewport)) {
            m_last_error = m_renderer.GetLastError();
            m_renderer.EndFrame();
            return Graphics::FrameResult::Error;
        }
        if (!m_world.UpdateTransforms()) {
            m_last_error = "World transform hierarchy could not be updated.";
            m_renderer.EndFrame();
            return Graphics::FrameResult::Error;
        }

        struct DrawItem {
            Graphics::MeshHandle mesh;
            Graphics::TextureHandle texture;
            glm::mat4 model;
            glm::mat4 model_view_projection;
            bool alpha_blended;
            float clip_depth;
        };
        std::vector<DrawItem> draw_items;
        m_world.GetRegistry().Each<Transform, Graphics::MeshRender>(
            [&draw_items, &view_projection](
                ECS::Entity,
                Transform& transform,
                Graphics::MeshRender& mesh_render) {
                if (!mesh_render.visible) {
                    return;
                }
                const auto& world = transform.GetWorldMatrix();
                const auto clip_position = view_projection * world[3];
                float clip_depth = -std::numeric_limits<float>::infinity();
                if (std::isfinite(clip_position.z) &&
                    std::isfinite(clip_position.w) &&
                    std::abs(clip_position.w) >
                        std::numeric_limits<float>::epsilon()) {
                    const float projected_depth =
                        clip_position.z / clip_position.w;
                    if (std::isfinite(projected_depth)) {
                        clip_depth = projected_depth;
                    }
                }
                draw_items.push_back({
                    mesh_render.mesh, mesh_render.texture,
                    world, view_projection * world,
                    mesh_render.alpha_blended, clip_depth});
            });

        std::stable_sort(
            draw_items.begin(), draw_items.end(),
            [](const DrawItem& left, const DrawItem& right) {
                if (left.alpha_blended != right.alpha_blended) {
                    return !left.alpha_blended;
                }
                return left.alpha_blended &&
                       left.clip_depth > right.clip_depth;
            });
        Graphics::MeshDraw3DParameters scene_parameters;
        ApplySceneLight(m_world, scene_parameters);
        for (const auto& item : draw_items) {
            auto parameters = scene_parameters;
            parameters.model_view_projection =
                item.model_view_projection;
            parameters.model = item.model;
            parameters.camera_position = camera_position;
            parameters.alpha_blended = item.alpha_blended;
            const bool mesh_draw_succeeded = item.texture
                ? m_renderer.DrawMesh(
                      item.mesh, item.texture, parameters)
                : m_renderer.DrawMesh(
                      item.mesh, parameters);
            if (!mesh_draw_succeeded) {
                m_last_error = m_renderer.GetLastError();
                m_renderer.EndFrame();
                return Graphics::FrameResult::Error;
            }
        }
        m_last_error.clear();
        return frame_result;
    }

    Graphics::FrameResult Engine::BeginFrame2D(
        const glm::mat4& view_projection,
        const Graphics::Viewport& viewport)
    {
        return BeginFrame2D(view_projection, viewport, {});
    }

    Graphics::FrameResult Engine::BeginFrame2D(
        const glm::mat4& view_projection,
        const Graphics::Viewport& viewport,
        const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback)
    {
        const auto frame_result = m_renderer.BeginFrame(pre_render_callback);
        if (frame_result != Graphics::FrameResult::Ready) {
            return frame_result;
        }
        if (!m_renderer.SetViewport(viewport)) {
            m_last_error = m_renderer.GetLastError();
            m_renderer.EndFrame();
            return Graphics::FrameResult::Error;
        }
        if (!m_world.UpdateTransforms()) {
            m_last_error = "World transform hierarchy could not be updated.";
            m_renderer.EndFrame();
            return Graphics::FrameResult::Error;
        }

        struct DrawItem {
            ECS::Entity entity;
            std::int32_t layer;
            Graphics::MeshHandle mesh;
            Graphics::TextureHandle texture;
            glm::vec4 tint;
            glm::vec4 texture_region;
        };
        std::vector<DrawItem> draw_items;
        m_world.GetRegistry().Each<Transform, Graphics::MeshRender2D>(
            [this, &draw_items](ECS::Entity entity,
                          Transform&,
                          Graphics::MeshRender2D& renderable) {
                if (renderable.visible) {
                    const auto* sprite_sheet =
                        m_world.GetRegistry()
                            .TryGet<Graphics::SpriteSheet>(entity);
                    draw_items.push_back({
                        entity, renderable.layer, renderable.mesh,
                        renderable.texture, renderable.tint,
                        sprite_sheet
                            ? sprite_sheet->GetTextureRegion()
                            : glm::vec4{0.0f, 0.0f, 1.0f, 1.0f}});
                }
            });
        std::stable_sort(
            draw_items.begin(),
            draw_items.end(),
            [](const DrawItem& left, const DrawItem& right) {
                return left.layer < right.layer;
            });

        for (const auto& item : draw_items) {
            const auto* transform = m_world.TryGetTransform(item.entity);
            const bool draw_succeeded = transform &&
                (item.texture
                    ? m_renderer.DrawMesh2D(
                          item.mesh, item.texture, item.tint,
                          item.texture_region,
                          view_projection * transform->GetWorldMatrix())
                    : m_renderer.DrawMesh2D(
                          item.mesh,
                          view_projection * transform->GetWorldMatrix()));
            if (!draw_succeeded) {
                m_last_error = transform
                    ? m_renderer.GetLastError()
                    : "2D renderable entity lost its Transform during drawing.";
                m_renderer.EndFrame();
                return Graphics::FrameResult::Error;
            }
        }
        m_last_error.clear();
        return frame_result;
    }

    bool Engine::StepPhysics(float delta_seconds)
    {
        if (!m_world.StepPhysics(delta_seconds)) {
            m_last_error = m_world.GetLastError();
            return false;
        }
        m_last_error.clear();
        return true;
    }

    bool Engine::EndFrame()
    {
        return m_renderer.EndFrame();
    }

    void Engine::Shutdown()
    {
        const bool physics_2d_detached = m_world.DetachPhysics2DWorld();
        if (!physics_2d_detached) {
            m_last_error = m_world.GetLastError();
        }
        const bool physics_detached = m_world.DetachPhysicsWorld();
        if (!physics_detached) {
            m_last_error = m_world.GetLastError();
        }
        m_physics_2d.Shutdown();
        m_physics.Shutdown();
        m_renderer.Shutdown();
        m_audio.Shutdown();
        m_assets.Shutdown();
        m_input.Reset();
        m_clock.Reset();
        m_last_counter = 0;
        m_quit_requested = false;
        m_paused = false;
        if (physics_detached && physics_2d_detached) {
            m_last_error.clear();
        }
    }

    bool Engine::IsInitialized() const
    {
        return m_renderer.IsInitialized() && m_physics.IsInitialized() &&
               m_physics_2d.IsInitialized() && m_audio.IsInitialized() &&
               m_assets.IsInitialized();
    }

    bool Engine::IsQuitRequested() const
    {
        return m_quit_requested;
    }

    Graphics::Renderer& Engine::GetRenderer()
    {
        return m_renderer;
    }

    const Graphics::Renderer& Engine::GetRenderer() const
    {
        return m_renderer;
    }

    InputManager& Engine::GetInput()
    {
        return m_input;
    }

    const InputManager& Engine::GetInput() const
    {
        return m_input;
    }

    Audio::AudioEngine& Engine::GetAudio()
    {
        return m_audio;
    }

    const Audio::AudioEngine& Engine::GetAudio() const
    {
        return m_audio;
    }

    Physics::PhysicsWorld& Engine::GetPhysics()
    {
        return m_physics;
    }

    const Physics::PhysicsWorld& Engine::GetPhysics() const
    {
        return m_physics;
    }

    Physics::Physics2DWorld& Engine::GetPhysics2D()
    {
        return m_physics_2d;
    }

    const Physics::Physics2DWorld& Engine::GetPhysics2D() const
    {
        return m_physics_2d;
    }

    World& Engine::GetWorld()
    {
        return m_world;
    }

    const World& Engine::GetWorld() const
    {
        return m_world;
    }

    Assets::AssetManager& Engine::GetAssets()
    {
        return m_assets;
    }

    const Assets::AssetManager& Engine::GetAssets() const
    {
        return m_assets;
    }

    bool Engine::SetPaused(bool paused)
    {
        if (!IsInitialized()) {
            m_last_error = "Engine must be initialized before changing pause state.";
            return false;
        }
        m_paused = paused;
        m_clock.Reset();
        m_last_error.clear();
        return true;
    }

    bool Engine::IsPaused() const noexcept
    {
        return m_paused;
    }

    const std::string& Engine::GetLastError() const
    {
        if (!m_last_error.empty()) {
            return m_last_error;
        }
        if (!m_renderer.GetLastError().empty()) {
            return m_renderer.GetLastError();
        }
        if (!m_audio.GetLastError().empty()) {
            return m_audio.GetLastError();
        }
        if (!m_world.GetLastError().empty()) {
            return m_world.GetLastError();
        }
        if (!m_assets.GetLastError().empty()) {
            return m_assets.GetLastError();
        }
        if (!m_physics_2d.GetLastError().empty()) {
            return m_physics_2d.GetLastError();
        }
        return m_physics.GetLastError();
    }

} // namespace Stratium
