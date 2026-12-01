#pragma once

#include "StratiumEngine/Core/FixedStepClock.hpp"
#include "StratiumEngine/Core/World.hpp"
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
            const EngineTimingConfig& timing_config = {});
        bool Tick(const TickCallbacks& callbacks = {}, EngineTiming* timing = nullptr);
        bool Tick(
            float elapsed_seconds,
            const TickCallbacks& callbacks = {},
            EngineTiming* timing = nullptr);
        bool PollEvents();
        bool StepPhysics(float delta_seconds);
        Graphics::FrameResult BeginFrame();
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
        const std::string& GetLastError() const;

    private:
        Graphics::Renderer m_renderer;
        InputManager m_input;
        Audio::AudioEngine m_audio;
        Physics::PhysicsWorld m_physics;
        Physics::Physics2DWorld m_physics_2d;
        World m_world;
        FixedStepClock m_clock;
        std::uint64_t m_last_counter = 0;
        bool m_quit_requested = false;
        std::string m_last_error;
    };

} // namespace Stratium
