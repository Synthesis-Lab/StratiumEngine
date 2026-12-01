#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <string>

namespace Stratium {

    class InputManager {
    public:
        static constexpr std::size_t MouseButtonCount = 8;

        void BeginFrame();
        void ProcessEvent(const SDL_Event& event);
        void Reset();

        bool IsKeyDown(SDL_Scancode key) const;
        bool WasKeyPressed(SDL_Scancode key) const;
        bool WasKeyReleased(SDL_Scancode key) const;

        bool IsMouseButtonDown(Uint8 button) const;
        bool WasMouseButtonPressed(Uint8 button) const;
        bool WasMouseButtonReleased(Uint8 button) const;

        float GetMouseX() const;
        float GetMouseY() const;
        float GetMouseDeltaX() const;
        float GetMouseDeltaY() const;
        float GetMouseWheelX() const;
        float GetMouseWheelY() const;
        SDL_Keymod GetKeyModifiers() const;
        const std::string& GetTextInput() const;

    private:
        static bool IsValidKey(SDL_Scancode key);
        static bool IsValidMouseButton(Uint8 button);

        std::array<bool, SDL_SCANCODE_COUNT> m_keys_down{};
        std::array<bool, SDL_SCANCODE_COUNT> m_keys_pressed{};
        std::array<bool, SDL_SCANCODE_COUNT> m_keys_released{};
        std::array<bool, MouseButtonCount> m_mouse_buttons_down{};
        std::array<bool, MouseButtonCount> m_mouse_buttons_pressed{};
        std::array<bool, MouseButtonCount> m_mouse_buttons_released{};
        float m_mouse_x = 0.0f;
        float m_mouse_y = 0.0f;
        float m_mouse_delta_x = 0.0f;
        float m_mouse_delta_y = 0.0f;
        float m_mouse_wheel_x = 0.0f;
        float m_mouse_wheel_y = 0.0f;
        SDL_Keymod m_key_modifiers = SDL_KMOD_NONE;
        std::string m_text_input;
    };

} // namespace Stratium
