#include "ScriptEngineSystemBindings.hpp"

#include "StratiumEngine/Input/InputManager.hpp"

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <string>
#include <tuple>

namespace Stratium::Scripting::Detail {
    namespace {

        bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z);
        }

        Uint8 ParseMouseButton(const std::string& name)
        {
            std::string normalized = name;
            std::transform(
                normalized.begin(), normalized.end(), normalized.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (normalized == "left") {
                return SDL_BUTTON_LEFT;
            }
            if (normalized == "middle") {
                return SDL_BUTTON_MIDDLE;
            }
            if (normalized == "right") {
                return SDL_BUTTON_RIGHT;
            }
            if (normalized == "x1") {
                return SDL_BUTTON_X1;
            }
            if (normalized == "x2") {
                return SDL_BUTTON_X2;
            }
            throw sol::error(
                "Unknown mouse button; expected left, middle, right, x1, or x2.");
        }

    } // namespace

    sol::table CreateMathModule(sol::state& lua)
    {
        auto module = lua.create_table();
        module.set_function("vec2", [](float x, float y) {
            return glm::vec2{x, y};
        });
        module.set_function(
            "vec3", [](float x, float y, float z) {
                return glm::vec3{x, y, z};
            });
        module.set_function(
            "quat", [](float w, float x, float y, float z) {
                const float length_squared =
                    w * w + x * x + y * y + z * z;
                if (!std::isfinite(length_squared) ||
                    length_squared <= std::numeric_limits<float>::epsilon()) {
                    throw sol::error(
                        "Quaternion values must be finite and non-zero.");
                }
                return glm::normalize(glm::quat{w, x, y, z});
            });
        module.set_function("vec4", [](float x, float y, float z, float w) {
            return glm::vec4{x, y, z, w};
        });
        module.set_function(
            "dot", [](const glm::vec3& left, const glm::vec3& right) {
                return glm::dot(left, right);
            });
        module.set_function(
            "cross", [](const glm::vec3& left, const glm::vec3& right) {
                return glm::cross(left, right);
            });
        module.set_function("length", [](const glm::vec3& value) {
            return glm::length(value);
        });
        module.set_function(
            "normalize", [](const glm::vec3& value) {
                const float length = glm::length(value);
                if (!IsFinite(value) || !std::isfinite(length) ||
                    length <= std::numeric_limits<float>::epsilon()) {
                    throw sol::error(
                        "Cannot normalize a non-finite or zero vector.");
                }
                return value / length;
            });
        module.set_function(
            "distance", [](const glm::vec3& left, const glm::vec3& right) {
                return glm::distance(left, right);
            });
        module.set_function(
            "lerp",
            [](const glm::vec3& start, const glm::vec3& end, float amount) {
                if (!IsFinite(start) || !IsFinite(end) ||
                    !std::isfinite(amount)) {
                    throw sol::error("Lerp arguments must be finite.");
                }
                return glm::mix(start, end, amount);
            });
        return module;
    }

    sol::table CreateRuntimeModule(
        sol::state& lua, const std::function<void()>& request_quit)
    {
        auto module = lua.create_table();
        module.set_function("quit", [request_quit] {
            if (!request_quit) {
                return std::tuple{
                    false, std::string{"Runtime quit service is unavailable."}};
            }
            request_quit();
            return std::tuple{true, std::string{}};
        });
        return module;
    }

    sol::table CreateInputModule(sol::state& lua, InputManager* input)
    {
        auto module = lua.create_table();
        module.set_function("is_available", [input] {
            return input != nullptr;
        });
        module.set_function(
            "is_key_down", [input](const std::string& name) {
                const auto key = SDL_GetScancodeFromName(name.c_str());
                if (key == SDL_SCANCODE_UNKNOWN) {
                    throw sol::error("Unknown SDL scancode name: " + name);
                }
                return input && input->IsKeyDown(key);
            });
        module.set_function(
            "was_key_pressed", [input](const std::string& name) {
                const auto key = SDL_GetScancodeFromName(name.c_str());
                if (key == SDL_SCANCODE_UNKNOWN) {
                    throw sol::error("Unknown SDL scancode name: " + name);
                }
                return input && input->WasKeyPressed(key);
            });
        module.set_function(
            "was_key_released", [input](const std::string& name) {
                const auto key = SDL_GetScancodeFromName(name.c_str());
                if (key == SDL_SCANCODE_UNKNOWN) {
                    throw sol::error("Unknown SDL scancode name: " + name);
                }
                return input && input->WasKeyReleased(key);
            });
        module.set_function(
            "is_mouse_button_down", [input](const std::string& name) {
                const auto button = ParseMouseButton(name);
                return input && input->IsMouseButtonDown(button);
            });
        module.set_function(
            "was_mouse_button_pressed", [input](const std::string& name) {
                const auto button = ParseMouseButton(name);
                return input && input->WasMouseButtonPressed(button);
            });
        module.set_function(
            "was_mouse_button_released", [input](const std::string& name) {
                const auto button = ParseMouseButton(name);
                return input && input->WasMouseButtonReleased(button);
            });
        module.set_function("mouse_position", [input] {
            return input
                ? glm::vec2{input->GetMouseX(), input->GetMouseY()}
                : glm::vec2{0.0f};
        });
        module.set_function("mouse_delta", [input] {
            return input
                ? glm::vec2{input->GetMouseDeltaX(), input->GetMouseDeltaY()}
                : glm::vec2{0.0f};
        });
        module.set_function("mouse_wheel", [input] {
            return input
                ? glm::vec2{input->GetMouseWheelX(), input->GetMouseWheelY()}
                : glm::vec2{0.0f};
        });
        module.set_function("text_input", [input] {
            return input ? input->GetTextInput() : std::string{};
        });
        module.set_function("modifiers", [&lua, input] {
            auto modifiers = lua.create_table();
            const auto mask = input ? input->GetKeyModifiers() : SDL_KMOD_NONE;
            modifiers["shift"] = (mask & SDL_KMOD_SHIFT) != 0;
            modifiers["ctrl"] = (mask & SDL_KMOD_CTRL) != 0;
            modifiers["alt"] = (mask & SDL_KMOD_ALT) != 0;
            modifiers["gui"] = (mask & SDL_KMOD_GUI) != 0;
            return modifiers;
        });
        return module;
    }

} // namespace Stratium::Scripting::Detail