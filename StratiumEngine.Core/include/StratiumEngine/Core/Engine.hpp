#pragma once

#include "StratiumEngine/Audio/AudioEngine.hpp"
#include "StratiumEngine/Graphics/Renderer.hpp"
#include "StratiumEngine/Input/InputManager.hpp"
#include "StratiumEngine/Physics/PhysicsWorld.hpp"

#include <string>

namespace Stratium {

    class Engine {
    public:
        bool Initialize(const Graphics::RendererConfig& renderer_config = {});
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
        const std::string& GetLastError() const;

    private:
        Graphics::Renderer m_renderer;
        InputManager m_input;
        Audio::AudioEngine m_audio;
        Physics::PhysicsWorld m_physics;
        bool m_quit_requested = false;
        std::string m_last_error;
    };

} // namespace Stratium
