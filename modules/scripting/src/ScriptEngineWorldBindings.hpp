#pragma once

#include "LuaCApi.hpp"
#include "StratiumEngine/Core/World.hpp"

namespace Stratium::Scripting::Detail {

    void PushEntityModule(lua_State* lua, World* world);
    void PushSceneModule(lua_State* lua, World* world);
    void PushCoreModule(
        lua_State* lua, World* world, const bool* scripts_running);
    void PushECSModule(lua_State* lua, World* world);
    void PushTransformModule(lua_State* lua, World* world);

} // namespace Stratium::Scripting::Detail