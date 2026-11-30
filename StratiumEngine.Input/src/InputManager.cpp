#include "StratiumEngine/Input/InputManager.hpp"

namespace Stratium {

    void InputManager::BeginFrame()
    {
        m_keys_pressed.fill(false);
        m_keys_released.fill(false);
        m_mouse_buttons_pressed.fill(false);
        m_mouse_buttons_released.fill(false);
        m_mouse_delta_x = 0.0f;
        m_mouse_delta_y = 0.0f;
        m_mouse_wheel_x = 0.0f;
        m_mouse_wheel_y = 0.0f;
        m_text_input.clear();
    }

    void InputManager::ProcessEvent(const SDL_Event& event)
    {
        switch (event.type) {
        case SDL_EVENT_KEY_DOWN: {
            const SDL_Scancode key = event.key.scancode;
            if (IsValidKey(key)) {
                if (!m_keys_down[key]) {
                    m_keys_pressed[key] = true;
                }
                m_keys_down[key] = true;
            }
            m_key_modifiers = event.key.mod;
            break;
        }
        case SDL_EVENT_KEY_UP: {
            const SDL_Scancode key = event.key.scancode;
            if (IsValidKey(key)) {
                if (m_keys_down[key]) {
                    m_keys_released[key] = true;
                }
                m_keys_down[key] = false;
            }
            m_key_modifiers = event.key.mod;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            const Uint8 button = event.button.button;
            if (IsValidMouseButton(button)) {
                if (!m_mouse_buttons_down[button]) {
                    m_mouse_buttons_pressed[button] = true;
                }
                m_mouse_buttons_down[button] = true;
            }
            m_mouse_x = event.button.x;
            m_mouse_y = event.button.y;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const Uint8 button = event.button.button;
            if (IsValidMouseButton(button)) {
                if (m_mouse_buttons_down[button]) {
                    m_mouse_buttons_released[button] = true;
                }
                m_mouse_buttons_down[button] = false;
            }
            m_mouse_x = event.button.x;
            m_mouse_y = event.button.y;
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            m_mouse_x = event.motion.x;
            m_mouse_y = event.motion.y;
            m_mouse_delta_x += event.motion.xrel;
            m_mouse_delta_y += event.motion.yrel;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            m_mouse_x = event.wheel.mouse_x;
            m_mouse_y = event.wheel.mouse_y;
            if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
                m_mouse_wheel_x -= event.wheel.x;
                m_mouse_wheel_y -= event.wheel.y;
            } else {
                m_mouse_wheel_x += event.wheel.x;
                m_mouse_wheel_y += event.wheel.y;
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (event.text.text) {
                m_text_input += event.text.text;
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            for (std::size_t key = 0; key < m_keys_down.size(); ++key) {
                if (m_keys_down[key]) {
                    m_keys_released[key] = true;
                }
                m_keys_down[key] = false;
            }
            for (std::size_t button = 0; button < m_mouse_buttons_down.size(); ++button) {
                if (m_mouse_buttons_down[button]) {
                    m_mouse_buttons_released[button] = true;
                }
                m_mouse_buttons_down[button] = false;
            }
            m_key_modifiers = SDL_KMOD_NONE;
            break;
        default:
            break;
        }
    }

    void InputManager::Reset()
    {
        BeginFrame();
        m_keys_down.fill(false);
        m_mouse_buttons_down.fill(false);
        m_mouse_x = 0.0f;
        m_mouse_y = 0.0f;
        m_key_modifiers = SDL_KMOD_NONE;
    }

    bool InputManager::IsKeyDown(SDL_Scancode key) const
    {
        return IsValidKey(key) && m_keys_down[key];
    }

    bool InputManager::WasKeyPressed(SDL_Scancode key) const
    {
        return IsValidKey(key) && m_keys_pressed[key];
    }

    bool InputManager::WasKeyReleased(SDL_Scancode key) const
    {
        return IsValidKey(key) && m_keys_released[key];
    }

    bool InputManager::IsMouseButtonDown(Uint8 button) const
    {
        return IsValidMouseButton(button) && m_mouse_buttons_down[button];
    }

    bool InputManager::WasMouseButtonPressed(Uint8 button) const
    {
        return IsValidMouseButton(button) && m_mouse_buttons_pressed[button];
    }

    bool InputManager::WasMouseButtonReleased(Uint8 button) const
    {
        return IsValidMouseButton(button) && m_mouse_buttons_released[button];
    }

    float InputManager::GetMouseX() const
    {
        return m_mouse_x;
    }

    float InputManager::GetMouseY() const
    {
        return m_mouse_y;
    }

    float InputManager::GetMouseDeltaX() const
    {
        return m_mouse_delta_x;
    }

    float InputManager::GetMouseDeltaY() const
    {
        return m_mouse_delta_y;
    }

    float InputManager::GetMouseWheelX() const
    {
        return m_mouse_wheel_x;
    }

    float InputManager::GetMouseWheelY() const
    {
        return m_mouse_wheel_y;
    }

    SDL_Keymod InputManager::GetKeyModifiers() const
    {
        return m_key_modifiers;
    }

    const std::string& InputManager::GetTextInput() const
    {
        return m_text_input;
    }

    bool InputManager::IsValidKey(SDL_Scancode key)
    {
        return key > SDL_SCANCODE_UNKNOWN && key < SDL_SCANCODE_COUNT;
    }

    bool InputManager::IsValidMouseButton(Uint8 button)
    {
        return button > 0 && button < MouseButtonCount;
    }

} // namespace Stratium
