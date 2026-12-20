#pragma once

#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Physics/Physics2DWorld.hpp"
#include "StratiumEngine/Physics/PhysicsWorld.hpp"

#include <sol/sol.hpp>

#include <functional>

namespace Stratium::Scripting::Detail {

    sol::table CreatePhysicsModule(
        sol::state& lua, World* world, Physics::PhysicsWorld* physics,
        Physics::Physics2DWorld* physics_2d,
        std::function<ECS::Entity(Physics::BodyHandle)> find_entity_3d,
        std::function<ECS::Entity(Physics::Body2DHandle)> find_entity_2d);

} // namespace Stratium::Scripting::Detail