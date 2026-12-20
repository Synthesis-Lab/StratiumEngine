#pragma once

#include "StratiumEngine/Core/FixedStepClock.hpp"
#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Assets/AssetManager.hpp"
#include "StratiumEngine/Audio/AudioEngine.hpp"
#include "StratiumEngine/Graphics/Renderer.hpp"
#include "StratiumEngine/Input/InputManager.hpp"
#include "StratiumEngine/Physics/Physics2DWorld.hpp"
#include "StratiumEngine/Physics/PhysicsWorld.hpp"

#include <functional>
#include <string>

namespace Stratium {

    struct TickCallbacks {
        std::function<void(World&, float)> fixed_update;
        std::function<void(World&, float)> update;
    };

    class Engine {
    public:
        bool Initialize(
            const Graphics::RendererConfig& renderer_config = {},
            const EngineTimingConfig& timing_config = {},
            const Assets::AssetManagerConfig& assets_config =
                Assets::AssetManagerConfig{"."});
        bool SetPaused(bool paused);
        bool IsPaused() const noexcept;
        bool Tick(const TickCallbacks& callbacks = {}, EngineTiming* timing = nullptr);
        bool Tick(
            float elapsed_seconds,
            const TickCallbacks& callbacks = {},
            EngineTiming* timing = nullptr);
        bool PollEvents(
            const std::function<void(const SDL_Event&)>& event_callback = {});
        bool StepPhysics(float delta_seconds);
        Graphics::FrameResult BeginFrame();
        Graphics::FrameResult BeginFrame(
            const glm::mat4& view_projection,
            const Graphics::Viewport& viewport);
        Graphics::FrameResult BeginFrame(
            const glm::mat4& view_projection,
            const Graphics::Viewport& viewport,
            const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback);
        Graphics::FrameResult BeginFrame(
            const glm::mat4& view_projection,
            const Graphics::Viewport& viewport,
            const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback,
            const glm::vec3& camera_position);
        Graphics::FrameResult BeginFrame2D(
            const glm::mat4& view_projection,
            const Graphics::Viewport& viewport);
        Graphics::FrameResult BeginFrame2D(
            const glm::mat4& view_projection,
            const Graphics::Viewport& viewport,
            const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback);
        bool EndFrame();
        void Shutdown();

        bool IsInitialized() const;
        bool IsQuitRequested() const;
        Graphics::Renderer& GetRenderer();
        const Graphics::Renderer& GetRenderer() const;
        InputManager& GetInput();
        const InputManager& GetInput() const;
        Audio::AudioEngine& GetAudio();
        const Audio::AudioEngine& GetAudio() const;
        Physics::PhysicsWorld& GetPhysics();
        const Physics::PhysicsWorld& GetPhysics() const;
        Physics::Physics2DWorld& GetPhysics2D();
        const Physics::Physics2DWorld& GetPhysics2D() const;
        World& GetWorld();
        const World& GetWorld() const;
        Assets::AssetManager& GetAssets();
        const Assets::AssetManager& GetAssets() const;
        const std::string& GetLastError() const;

    private:
        Graphics::Renderer m_renderer;
        InputManager m_input;
        Audio::AudioEngine m_audio;
        Physics::PhysicsWorld m_physics;
        Physics::Physics2DWorld m_physics_2d;
        World m_world;
        Assets::AssetManager m_assets;
        FixedStepClock m_clock;
        std::uint64_t m_last_counter = 0;
        bool m_quit_requested = false;
        bool m_paused = false;
        std::string m_last_error;
    };

} // namespace Stratium
