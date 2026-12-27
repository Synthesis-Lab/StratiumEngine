#include "ScriptEngineSystemBindings.hpp"

#include "StratiumEngine/Input/InputManager.hpp"

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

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
            throw std::runtime_error(
                "Unknown mouse button; expected left, middle, right, x1, or x2.");
        }

    } // namespace

    void PushMathModule(lua_State* lua)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);

        SetTableFunction(lua, module_index, "vec2", [](lua_State* state) {
            PushVec2(state, glm::vec2{CheckFloat(state, 1), CheckFloat(state, 2)});
            return 1;
        });
        SetTableFunction(lua, module_index, "vec3", [](lua_State* state) {
            PushVec3(
                state,
                glm::vec3{
                    CheckFloat(state, 1), CheckFloat(state, 2),
                    CheckFloat(state, 3)});
            return 1;
        });
        SetTableFunction(lua, module_index, "quat", [](lua_State* state) {
            const float w = CheckFloat(state, 1);
            const float x = CheckFloat(state, 2);
            const float y = CheckFloat(state, 3);
            const float z = CheckFloat(state, 4);
            const float length_squared = w * w + x * x + y * y + z * z;
            if (!std::isfinite(length_squared) ||
                length_squared <= std::numeric_limits<float>::epsilon()) {
                throw std::runtime_error(
                    "Quaternion values must be finite and non-zero.");
            }
            PushQuat(state, glm::normalize(glm::quat{w, x, y, z}));
            return 1;
        });
        SetTableFunction(lua, module_index, "vec4", [](lua_State* state) {
            PushVec4(
                state,
                glm::vec4{
                    CheckFloat(state, 1), CheckFloat(state, 2),
                    CheckFloat(state, 3), CheckFloat(state, 4)});
            return 1;
        });
        SetTableFunction(lua, module_index, "dot", [](lua_State* state) {
            lua_pushnumber(
                state,
                static_cast<lua_Number>(
                    glm::dot(CheckVec3(state, 1), CheckVec3(state, 2))));
            return 1;
        });
        SetTableFunction(lua, module_index, "cross", [](lua_State* state) {
            PushVec3(
                state, glm::cross(CheckVec3(state, 1), CheckVec3(state, 2)));
            return 1;
        });
        SetTableFunction(lua, module_index, "length", [](lua_State* state) {
            lua_pushnumber(
                state,
                static_cast<lua_Number>(glm::length(CheckVec3(state, 1))));
            return 1;
        });
        SetTableFunction(lua, module_index, "normalize", [](lua_State* state) {
            const glm::vec3 value = CheckVec3(state, 1);
            const float length = glm::length(value);
            if (!IsFinite(value) || !std::isfinite(length) ||
                length <= std::numeric_limits<float>::epsilon()) {
                throw std::runtime_error(
                    "Cannot normalize a non-finite or zero vector.");
            }
            PushVec3(state, value / length);
            return 1;
        });
        SetTableFunction(lua, module_index, "distance", [](lua_State* state) {
            lua_pushnumber(
                state,
                static_cast<lua_Number>(
                    glm::distance(CheckVec3(state, 1), CheckVec3(state, 2))));
            return 1;
        });
        SetTableFunction(lua, module_index, "lerp", [](lua_State* state) {
            const glm::vec3 start = CheckVec3(state, 1);
            const glm::vec3 end = CheckVec3(state, 2);
            const float amount = CheckFloat(state, 3);
            if (!IsFinite(start) || !IsFinite(end) ||
                !std::isfinite(amount)) {
                throw std::runtime_error("Lerp arguments must be finite.");
            }
            PushVec3(state, glm::mix(start, end, amount));
            return 1;
        });
    }

    void PushRuntimeModule(
        lua_State* lua, const std::function<void()>& request_quit)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);
        SetTableFunction(
            lua, module_index, "quit", [request_quit](lua_State* state) {
                if (!request_quit) {
                    return PushBoolErrorTuple(
                        state, false, "Runtime quit service is unavailable.");
                }
                request_quit();
                return PushBoolErrorTuple(state, true, {});
            });
    }

    void PushInputModule(lua_State* lua, InputManager* input)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);

        SetTableFunction(
            lua, module_index, "is_available", [input](lua_State* state) {
                lua_pushboolean(state, input != nullptr ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "is_key_down", [input](lua_State* state) {
                const std::string name = CheckString(state, 1);
                const auto key = SDL_GetScancodeFromName(name.c_str());
                if (key == SDL_SCANCODE_UNKNOWN) {
                    throw std::runtime_error(
                        "Unknown SDL scancode name: " + name);
                }
                lua_pushboolean(state, (input && input->IsKeyDown(key)) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "was_key_pressed", [input](lua_State* state) {
                const std::string name = CheckString(state, 1);
                const auto key = SDL_GetScancodeFromName(name.c_str());
                if (key == SDL_SCANCODE_UNKNOWN) {
                    throw std::runtime_error(
                        "Unknown SDL scancode name: " + name);
                }
                lua_pushboolean(
                    state, (input && input->WasKeyPressed(key)) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "was_key_released", [input](lua_State* state) {
                const std::string name = CheckString(state, 1);
                const auto key = SDL_GetScancodeFromName(name.c_str());
                if (key == SDL_SCANCODE_UNKNOWN) {
                    throw std::runtime_error(
                        "Unknown SDL scancode name: " + name);
                }
                lua_pushboolean(
                    state, (input && input->WasKeyReleased(key)) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "is_mouse_button_down",
            [input](lua_State* state) {
                const auto button = ParseMouseButton(CheckString(state, 1));
                lua_pushboolean(
                    state, (input && input->IsMouseButtonDown(button)) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "was_mouse_button_pressed",
            [input](lua_State* state) {
                const auto button = ParseMouseButton(CheckString(state, 1));
                lua_pushboolean(
                    state,
                    (input && input->WasMouseButtonPressed(button)) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "was_mouse_button_released",
            [input](lua_State* state) {
                const auto button = ParseMouseButton(CheckString(state, 1));
                lua_pushboolean(
                    state,
                    (input && input->WasMouseButtonReleased(button)) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "mouse_position", [input](lua_State* state) {
                PushVec2(
                    state,
                    input ? glm::vec2{input->GetMouseX(), input->GetMouseY()}
                          : glm::vec2{0.0f});
                return 1;
            });
        SetTableFunction(
            lua, module_index, "mouse_delta", [input](lua_State* state) {
                PushVec2(
                    state,
                    input ? glm::vec2{
                                input->GetMouseDeltaX(), input->GetMouseDeltaY()}
                          : glm::vec2{0.0f});
                return 1;
            });
        SetTableFunction(
            lua, module_index, "mouse_wheel", [input](lua_State* state) {
                PushVec2(
                    state,
                    input ? glm::vec2{
                                input->GetMouseWheelX(), input->GetMouseWheelY()}
                          : glm::vec2{0.0f});
                return 1;
            });
        SetTableFunction(
            lua, module_index, "text_input", [input](lua_State* state) {
                PushValue(
                    state, input ? input->GetTextInput() : std::string{});
                return 1;
            });
        SetTableFunction(
            lua, module_index, "modifiers", [input](lua_State* state) {
                lua_newtable(state);
                const int modifiers_index = lua_gettop(state);
                const auto mask =
                    input ? input->GetKeyModifiers() : SDL_KMOD_NONE;
                SetTableField(
                    state, modifiers_index, "shift",
                    (mask & SDL_KMOD_SHIFT) != 0);
                SetTableField(
                    state, modifiers_index, "ctrl",
                    (mask & SDL_KMOD_CTRL) != 0);
                SetTableField(
                    state, modifiers_index, "alt",
                    (mask & SDL_KMOD_ALT) != 0);
                SetTableField(
                    state, modifiers_index, "gui",
                    (mask & SDL_KMOD_GUI) != 0);
                return 1;
            });
    }

} // namespace Stratium::Scripting::Detail