#pragma once

#include "StratiumEngine/Core/World.hpp"

#include <sol/sol.hpp>

#include <functional>

namespace Stratium::Scripting::Detail {

    sol::table CreateEntityModule(
        sol::state& lua, World* world,
        std::function<bool(ECS::Entity)> destroy_entity);
    sol::table CreateSceneModule(sol::state& lua, World* world);
    sol::table CreateCoreModule(
        sol::state& lua, World* world, const bool* scripts_running);
    sol::table CreateECSModule(sol::state& lua, World* world);
    sol::table CreateTransformModule(sol::state& lua, World* world);

} // namespace Stratium::Scripting::Detail