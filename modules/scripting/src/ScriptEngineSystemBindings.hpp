#pragma once

#include "LuaCApi.hpp"

#include <functional>

namespace Stratium {
    class InputManager;
}

namespace Stratium::Scripting::Detail {

    void PushMathModule(lua_State* lua);
    void PushRuntimeModule(
        lua_State* lua, const std::function<void()>& request_quit);
    void PushInputModule(lua_State* lua, InputManager* input);

} // namespace Stratium::Scripting::Detail