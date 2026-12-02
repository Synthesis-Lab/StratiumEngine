#include "StratiumEngine/Input/InputManager.hpp"

#include <cstdlib>
#include <iostream>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestKeyboardEdgesAndFrameState()
    {
        Stratium::InputManager input;
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = SDL_SCANCODE_A;
        event.key.mod = SDL_KMOD_SHIFT;
        input.ProcessEvent(event);
        Check(input.IsKeyDown(SDL_SCANCODE_A), "key down should be tracked");
        Check(input.WasKeyPressed(SDL_SCANCODE_A), "first key down should emit press edge");
        Check(input.GetKeyModifiers() == SDL_KMOD_SHIFT, "key modifiers should be tracked");

        event.key.repeat = true;
        input.ProcessEvent(event);
        Check(input.WasKeyPressed(SDL_SCANCODE_A),
            "repeated keydown should not erase the frame's press edge");

        input.BeginFrame();
        Check(input.IsKeyDown(SDL_SCANCODE_A), "held key should persist into the next frame");
        Check(!input.WasKeyPressed(SDL_SCANCODE_A), "press edge should reset each frame");

        event.type = SDL_EVENT_KEY_UP;
        event.key.mod = SDL_KMOD_NONE;
        input.ProcessEvent(event);
        Check(!input.IsKeyDown(SDL_SCANCODE_A), "key up should clear held state");
        Check(input.WasKeyReleased(SDL_SCANCODE_A), "key up should emit release edge");
        Check(!input.IsKeyDown(SDL_SCANCODE_UNKNOWN), "unknown key should be rejected");
        Check(!input.WasKeyPressed(SDL_SCANCODE_COUNT), "out-of-range key should be rejected");
    }

    void TestMouseMotionWheelAndText()
    {
        Stratium::InputManager input;
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = 100.0f;
        event.motion.y = 80.0f;
        event.motion.xrel = 7.0f;
        event.motion.yrel = -3.0f;
        input.ProcessEvent(event);
        Check(input.GetMouseX() == 100.0f && input.GetMouseY() == 80.0f,
            "mouse position should be tracked");
        Check(input.GetMouseDeltaX() == 7.0f && input.GetMouseDeltaY() == -3.0f,
            "mouse relative movement should be accumulated");

        event = {};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.x = 1.0f;
        event.wheel.y = 2.0f;
        input.ProcessEvent(event);
        Check(input.GetMouseWheelX() == 1.0f && input.GetMouseWheelY() == 2.0f,
            "wheel deltas should accumulate");
        event.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
        input.ProcessEvent(event);
        Check(input.GetMouseWheelX() == 0.0f && input.GetMouseWheelY() == 0.0f,
            "flipped wheel direction should invert its deltas");

        event = {};
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.text = "hello";
        input.ProcessEvent(event);
        Check(input.GetTextInput() == "hello", "text input should be collected");
        input.BeginFrame();
        Check(input.GetMouseDeltaX() == 0.0f && input.GetMouseDeltaY() == 0.0f,
            "relative mouse movement should reset each frame");
        Check(input.GetMouseWheelX() == 0.0f && input.GetMouseWheelY() == 0.0f,
            "wheel deltas should reset each frame");
        Check(input.GetTextInput().empty(), "text input should reset each frame");
    }

    void TestMouseButtonsFocusLossAndReset()
    {
        Stratium::InputManager input;
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.x = 12.0f;
        event.button.y = 18.0f;
        input.ProcessEvent(event);
        Check(input.IsMouseButtonDown(SDL_BUTTON_LEFT),
            "mouse button down should be tracked");
        Check(input.WasMouseButtonPressed(SDL_BUTTON_LEFT),
            "mouse button down should emit press edge");
        Check(input.GetMouseX() == 12.0f && input.GetMouseY() == 18.0f,
            "mouse button position should be tracked");

        event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        input.ProcessEvent(event);
        Check(!input.IsMouseButtonDown(SDL_BUTTON_LEFT),
            "focus loss should clear held mouse buttons");
        Check(input.WasMouseButtonReleased(SDL_BUTTON_LEFT),
            "focus loss should emit release edge");

        event.type = SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.button = 0;
        input.ProcessEvent(event);
        Check(!input.IsMouseButtonDown(0), "invalid mouse button should be rejected");
        Check(!input.WasMouseButtonPressed(0), "invalid mouse button edge should be rejected");

        input.Reset();
        Check(!input.IsMouseButtonDown(SDL_BUTTON_LEFT),
            "reset should clear mouse button state");
        Check(input.GetMouseX() == 0.0f && input.GetMouseY() == 0.0f,
            "reset should clear mouse position");
    }

} // namespace

int main()
{
    TestKeyboardEdgesAndFrameState();
    TestMouseMotionWheelAndText();
    TestMouseButtonsFocusLossAndReset();
    std::cout << "Input manager tests passed.\n";
    return EXIT_SUCCESS;
}
