#include "ScriptEnginePhysicsBindings.hpp"

#include "StratiumEngine/Core/RigidBody.hpp"
#include "StratiumEngine/Core/RigidBody2D.hpp"

#include <cmath>
#include <string>
#include <utility>

namespace Stratium::Scripting::Detail {
    namespace {

        bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z);
        }

    } // namespace

    void PushPhysicsModule(
        lua_State* lua, World* world, Physics::PhysicsWorld* physics,
        Physics::Physics2DWorld* physics_2d,
        std::function<ECS::Entity(Physics::BodyHandle)> find_entity_3d,
        std::function<ECS::Entity(Physics::Body2DHandle)> find_entity_2d)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);

        SetTableFunction(
            lua, module_index, "set_linear_velocity_2d",
            [world, physics_2d](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto velocity = CheckVec2(state, 2);
                if (!physics_2d || !world->IsAlive(entity) ||
                    !std::isfinite(velocity.x) || !std::isfinite(velocity.y)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                const auto* body =
                    world->GetRegistry().TryGet<RigidBody2D>(entity);
                lua_pushboolean(
                    state,
                    (body && body->GetHandle() &&
                     physics_2d->SetLinearVelocity(body->GetHandle(), velocity))
                        ? 1
                        : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_linear_velocity_3d",
            [world, physics](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto velocity = CheckVec3(state, 2);
                if (!physics || !world->IsAlive(entity) || !IsFinite(velocity)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                const auto* body = world->GetRegistry().TryGet<RigidBody>(entity);
                lua_pushboolean(
                    state,
                    (body && body->GetHandle() &&
                     physics->SetLinearVelocity(body->GetHandle(), velocity))
                        ? 1
                        : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "apply_impulse_2d",
            [world, physics_2d](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto impulse = CheckVec2(state, 2);
                if (!physics_2d || !world->IsAlive(entity) ||
                    !std::isfinite(impulse.x) || !std::isfinite(impulse.y)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                const auto* body =
                    world->GetRegistry().TryGet<RigidBody2D>(entity);
                lua_pushboolean(
                    state,
                    (body && body->GetHandle() &&
                     physics_2d->ApplyLinearImpulse(body->GetHandle(), impulse))
                        ? 1
                        : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "apply_impulse_3d",
            [world, physics](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto impulse = CheckVec3(state, 2);
                if (!physics || !world->IsAlive(entity) || !IsFinite(impulse)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                const auto* body = world->GetRegistry().TryGet<RigidBody>(entity);
                lua_pushboolean(
                    state,
                    (body && body->GetHandle() &&
                     physics->AddImpulse(body->GetHandle(), impulse))
                        ? 1
                        : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "get_body_state",
            [world, physics, physics_2d](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                if (!world->IsAlive(entity)) {
                    lua_pushnil(state);
                    return 1;
                }
                if (physics) {
                    const auto* body =
                        world->GetRegistry().TryGet<RigidBody>(entity);
                    if (body && body->GetHandle()) {
                        const auto body_state =
                            physics->GetBodyState(body->GetHandle());
                        if (body_state) {
                            lua_newtable(state);
                            const int result_index = lua_gettop(state);
                            SetTableField(state, result_index, "dimension", "3d");
                            SetTableField(
                                state, result_index, "position",
                                body_state->position);
                            SetTableField(
                                state, result_index, "rotation",
                                body_state->rotation);
                            SetTableField(
                                state, result_index, "velocity",
                                body_state->linear_velocity);
                            SetTableField(
                                state, result_index, "active",
                                body_state->is_active);
                            return 1;
                        }
                    }
                }
                if (physics_2d) {
                    const auto* body =
                        world->GetRegistry().TryGet<RigidBody2D>(entity);
                    if (body && body->GetHandle()) {
                        const auto body_state =
                            physics_2d->GetBodyState(body->GetHandle());
                        if (body_state) {
                            lua_newtable(state);
                            const int result_index = lua_gettop(state);
                            SetTableField(state, result_index, "dimension", "2d");
                            SetTableField(
                                state, result_index, "position",
                                body_state->position);
                            SetTableField(
                                state, result_index, "angle", body_state->angle);
                            SetTableField(
                                state, result_index, "velocity",
                                body_state->linear_velocity);
                            SetTableField(
                                state, result_index, "angular_velocity",
                                body_state->angular_velocity);
                            SetTableField(
                                state, result_index, "active",
                                body_state->is_active);
                            return 1;
                        }
                    }
                }
                lua_pushnil(state);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "raycast_3d",
            [physics, find_entity_3d = std::move(find_entity_3d)](
                lua_State* state) {
                const auto origin = CheckVec3(state, 1);
                const auto direction = CheckVec3(state, 2);
                const float max_distance = CheckFloat(state, 3);
                if (!physics) {
                    return PushNilErrorTuple(
                        state, "3D Physics is unavailable.");
                }
                const auto hit = physics->RayCast(origin, direction, max_distance);
                if (!hit) {
                    return PushNilErrorTuple(state, physics->GetLastError());
                }
                const auto entity = find_entity_3d(hit->body);
                if (!entity) {
                    return PushNilErrorTuple(
                        state,
                        "Ray hit a body that is not attached to an entity.");
                }
                lua_newtable(state);
                const int result_index = lua_gettop(state);
                SetTableField(state, result_index, "entity", entity);
                SetTableField(state, result_index, "position", hit->position);
                SetTableField(state, result_index, "distance", hit->distance);
                lua_pushliteral(state, "");
                return 2;
            });
        SetTableFunction(
            lua, module_index, "raycast_2d",
            [physics_2d, find_entity_2d = std::move(find_entity_2d)](
                lua_State* state) {
                const auto origin = CheckVec2(state, 1);
                const auto direction = CheckVec2(state, 2);
                const float max_distance = CheckFloat(state, 3);
                if (!physics_2d) {
                    return PushNilErrorTuple(
                        state, "2D Physics is unavailable.");
                }
                const auto hit = physics_2d->RayCast(
                    origin, direction, max_distance);
                if (!hit) {
                    return PushNilErrorTuple(state, physics_2d->GetLastError());
                }
                const auto entity = find_entity_2d(hit->body);
                if (!entity) {
                    return PushNilErrorTuple(
                        state,
                        "Ray hit a body that is not attached to an entity.");
                }
                lua_newtable(state);
                const int result_index = lua_gettop(state);
                SetTableField(state, result_index, "entity", entity);
                SetTableField(state, result_index, "position", hit->position);
                SetTableField(state, result_index, "normal", hit->normal);
                SetTableField(state, result_index, "distance", hit->distance);
                lua_pushliteral(state, "");
                return 2;
            });
    }

} // namespace Stratium::Scripting::Detail