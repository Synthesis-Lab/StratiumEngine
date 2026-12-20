#include "ScriptEnginePhysicsBindings.hpp"

#include "StratiumEngine/Core/RigidBody.hpp"
#include "StratiumEngine/Core/RigidBody2D.hpp"

#include <cmath>
#include <string>
#include <tuple>
#include <utility>

namespace Stratium::Scripting::Detail {
    namespace {

        bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z);
        }

    } // namespace

    sol::table CreatePhysicsModule(
        sol::state& lua, World* world, Physics::PhysicsWorld* physics,
        Physics::Physics2DWorld* physics_2d,
        std::function<ECS::Entity(Physics::BodyHandle)> find_entity_3d,
        std::function<ECS::Entity(Physics::Body2DHandle)> find_entity_2d)
    {
        auto module = lua.create_table();
        module.set_function(
            "set_linear_velocity_2d",
            [world, physics_2d](ECS::Entity entity, const glm::vec2& velocity) {
                if (!physics_2d || !world->IsAlive(entity) ||
                    !std::isfinite(velocity.x) || !std::isfinite(velocity.y)) {
                    return false;
                }
                const auto* body =
                    world->GetRegistry().TryGet<RigidBody2D>(entity);
                return body && body->GetHandle() &&
                       physics_2d->SetLinearVelocity(body->GetHandle(), velocity);
            });
        module.set_function(
            "set_linear_velocity_3d",
            [world, physics](ECS::Entity entity, const glm::vec3& velocity) {
                if (!physics || !world->IsAlive(entity) || !IsFinite(velocity)) {
                    return false;
                }
                const auto* body = world->GetRegistry().TryGet<RigidBody>(entity);
                return body && body->GetHandle() &&
                       physics->SetLinearVelocity(body->GetHandle(), velocity);
            });
        module.set_function(
            "apply_impulse_2d",
            [world, physics_2d](ECS::Entity entity, const glm::vec2& impulse) {
                if (!physics_2d || !world->IsAlive(entity) ||
                    !std::isfinite(impulse.x) || !std::isfinite(impulse.y)) {
                    return false;
                }
                const auto* body =
                    world->GetRegistry().TryGet<RigidBody2D>(entity);
                return body && body->GetHandle() &&
                       physics_2d->ApplyLinearImpulse(body->GetHandle(), impulse);
            });
        module.set_function(
            "apply_impulse_3d",
            [world, physics](ECS::Entity entity, const glm::vec3& impulse) {
                if (!physics || !world->IsAlive(entity) || !IsFinite(impulse)) {
                    return false;
                }
                const auto* body = world->GetRegistry().TryGet<RigidBody>(entity);
                return body && body->GetHandle() &&
                       physics->AddImpulse(body->GetHandle(), impulse);
            });
        module.set_function(
            "get_body_state", [&lua, world, physics, physics_2d](ECS::Entity entity)
                -> sol::object {
                if (!world->IsAlive(entity)) {
                    return sol::make_object(lua, sol::nil);
                }
                if (physics) {
                    const auto* body =
                        world->GetRegistry().TryGet<RigidBody>(entity);
                    if (body && body->GetHandle()) {
                        const auto state = physics->GetBodyState(body->GetHandle());
                        if (state) {
                            auto result = lua.create_table();
                            result["dimension"] = "3d";
                            result["position"] = state->position;
                            result["rotation"] = state->rotation;
                            result["velocity"] = state->linear_velocity;
                            result["active"] = state->is_active;
                            return sol::make_object(lua, result);
                        }
                    }
                }
                if (physics_2d) {
                    const auto* body =
                        world->GetRegistry().TryGet<RigidBody2D>(entity);
                    if (body && body->GetHandle()) {
                        const auto state =
                            physics_2d->GetBodyState(body->GetHandle());
                        if (state) {
                            auto result = lua.create_table();
                            result["dimension"] = "2d";
                            result["position"] = state->position;
                            result["angle"] = state->angle;
                            result["velocity"] = state->linear_velocity;
                            result["angular_velocity"] = state->angular_velocity;
                            result["active"] = state->is_active;
                            return sol::make_object(lua, result);
                        }
                    }
                }
                return sol::make_object(lua, sol::nil);
            });
        module.set_function(
            "raycast_3d",
            [&lua, physics, find_entity_3d = std::move(find_entity_3d)](
                const glm::vec3& origin, const glm::vec3& direction,
                float max_distance) -> std::tuple<sol::object, std::string> {
                if (!physics) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "3D Physics is unavailable."};
                }
                const auto hit = physics->RayCast(origin, direction, max_distance);
                if (!hit) {
                    return {
                        sol::make_object(lua, sol::nil), physics->GetLastError()};
                }
                const auto entity = find_entity_3d(hit->body);
                if (!entity) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "Ray hit a body that is not attached to an entity."};
                }
                auto result = lua.create_table();
                result["entity"] = entity;
                result["position"] = hit->position;
                result["distance"] = hit->distance;
                return {sol::make_object(lua, result), {}};
            });
        module.set_function(
            "raycast_2d",
            [&lua, physics_2d, find_entity_2d = std::move(find_entity_2d)](
                const glm::vec2& origin, const glm::vec2& direction,
                float max_distance) -> std::tuple<sol::object, std::string> {
                if (!physics_2d) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "2D Physics is unavailable."};
                }
                const auto hit = physics_2d->RayCast(
                    origin, direction, max_distance);
                if (!hit) {
                    return {
                        sol::make_object(lua, sol::nil),
                        physics_2d->GetLastError()};
                }
                const auto entity = find_entity_2d(hit->body);
                if (!entity) {
                    return {
                        sol::make_object(lua, sol::nil),
                        "Ray hit a body that is not attached to an entity."};
                }
                auto result = lua.create_table();
                result["entity"] = entity;
                result["position"] = hit->position;
                result["normal"] = hit->normal;
                result["distance"] = hit->distance;
                return {sol::make_object(lua, result), {}};
            });
        return module;
    }

} // namespace Stratium::Scripting::Detail