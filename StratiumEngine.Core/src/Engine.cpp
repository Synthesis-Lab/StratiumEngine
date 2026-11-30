#include "StratiumEngine/Core/Engine.hpp"

#include <SDL3/SDL.h>

namespace Stratium {

    bool Engine::Initialize(const Graphics::RendererConfig& renderer_config)
    {
        m_input.Reset();
        m_quit_requested = false;
        m_last_error.clear();
        if (!m_audio.Initialize()) {
            m_last_error = m_audio.GetLastError();
            return false;
        }
        if (!m_physics.Initialize()) {
            m_last_error = m_physics.GetLastError();
            m_audio.Shutdown();
            return false;
        }
        if (!m_renderer.Initialize(renderer_config)) {
            m_last_error = m_renderer.GetLastError();
            m_physics.Shutdown();
            m_audio.Shutdown();
            return false;
        }
        return true;
    }

    bool Engine::PollEvents()
    {
        if (!IsInitialized()) {
            return false;
        }

        m_input.BeginFrame();
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            m_input.ProcessEvent(event);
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
        return m_renderer.BeginFrame();
    }

    bool Engine::StepPhysics(float delta_seconds)
    {
        if (m_physics.Step(delta_seconds)) {
            m_last_error.clear();
            return true;
        }
        m_last_error = m_physics.GetLastError();
        return false;
    }

    bool Engine::EndFrame()
    {
        return m_renderer.EndFrame();
    }

    void Engine::Shutdown()
    {
        m_physics.Shutdown();
        m_renderer.Shutdown();
        m_audio.Shutdown();
        m_input.Reset();
        m_quit_requested = false;
        m_last_error.clear();
    }

    bool Engine::IsInitialized() const
    {
        return m_renderer.IsInitialized() && m_physics.IsInitialized() && m_audio.IsInitialized();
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
        return m_physics.GetLastError();
    }

} // namespace Stratium
