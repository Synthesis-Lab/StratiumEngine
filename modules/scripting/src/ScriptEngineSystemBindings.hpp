#pragma once

#include <sol/sol.hpp>

#include <functional>

namespace Stratium {
    class InputManager;
}

namespace Stratium::Scripting::Detail {

    sol::table CreateMathModule(sol::state& lua);
    sol::table CreateRuntimeModule(
        sol::state& lua, const std::function<void()>& request_quit);
    sol::table CreateInputModule(sol::state& lua, InputManager* input);

} // namespace Stratium::Scripting::Detail