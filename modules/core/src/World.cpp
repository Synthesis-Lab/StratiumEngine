#include "StratiumEngine/Core/World.hpp"

#include "StratiumEngine/Physics/Physics2DWorld.hpp"
#include "StratiumEngine/Physics/PhysicsWorld.hpp"

#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace Stratium {

    World::~World()
    {
        DetachPhysicsWorld();
        DetachPhysics2DWorld();
    }

    ECS::Entity World::CreateEntity(std::string name)
    {
        const auto entity = m_registry.CreateEntity();
        if (name.empty()) {
            name = "Entity " + std::to_string(entity.index);
        }
        m_registry.Emplace<EntityName>(entity, EntityName{std::move(name)});
        return entity;
    }

    bool World::DestroyEntity(ECS::Entity entity)
    {
        if (!IsAlive(entity)) {
            return false;
        }
        if (m_registry.IsIterating()) {
            throw std::logic_error(
                "Structural ECS changes are not allowed during component iteration.");
        }

        if (auto* rigid_body = m_registry.TryGet<RigidBody>(entity);
            rigid_body && rigid_body->m_handle && m_physics) {
            if (!m_physics->DestroyBody(rigid_body->m_handle)) {
                m_last_error = m_physics->GetLastError();
                return false;
            }
            rigid_body->m_handle = {};
        }
        if (auto* rigid_body = m_registry.TryGet<RigidBody2D>(entity);
            rigid_body && rigid_body->m_handle && m_physics_2d) {
            if (!m_physics_2d->DestroyBody(rigid_body->m_handle)) {
                m_last_error = m_physics_2d->GetLastError();
                return false;
            }
            rigid_body->m_handle = {};
        }

        m_registry.Each<Transform>([entity](ECS::Entity, Transform& transform) {
            if (transform.m_parent == entity) {
                transform.m_parent = {};
                transform.m_dirty = true;
            }
        });
        const bool destroyed = m_registry.DestroyEntity(entity);
        if (destroyed) {
            m_last_error.clear();
        }
        return destroyed;
    }

    bool World::Clear()
    {
        if (m_registry.IsIterating()) {
            m_last_error = "World cannot be cleared during component iteration.";
            return false;
        }
        for (const auto entity : m_registry.GetAliveEntities()) {
            if (!DestroyEntity(entity)) {
                if (m_last_error.empty()) {
                    m_last_error = "Could not destroy every entity while clearing World.";
                }
                return false;
            }
        }
        m_scene_type = scene_type::two_dimensional;
        m_last_error.clear();
        return true;
    }

    World::scene_type World::get_scene_type() const noexcept
    {
        return m_scene_type;
    }

    void World::set_scene_type(scene_type type) noexcept
    {
        m_scene_type = type;
    }

    bool World::IsAlive(ECS::Entity entity) const noexcept
    {
        return m_registry.IsAlive(entity);
    }

    std::size_t World::EntityCount() const noexcept
    {
        return m_registry.EntityCount();
    }

    bool World::SetEntityName(ECS::Entity entity, std::string name)
    {
        if (!IsAlive(entity) || name.empty()) {
            m_last_error = "Entity name requires a live entity and a non-empty name.";
            return false;
        }
        if (auto* entity_name = m_registry.TryGet<EntityName>(entity)) {
            entity_name->value = std::move(name);
        } else {
            m_registry.Emplace<EntityName>(entity, EntityName{std::move(name)});
        }
        m_last_error.clear();
        return true;
    }

    std::string_view World::GetEntityName(ECS::Entity entity) const noexcept
    {
        const auto* name = m_registry.TryGet<EntityName>(entity);
        return name ? std::string_view{name->value} : std::string_view{};
    }

    Transform& World::AddTransform(ECS::Entity entity)
    {
        return m_registry.Emplace<Transform>(entity);
    }

    Transform* World::TryGetTransform(ECS::Entity entity) noexcept
    {
        return m_registry.TryGet<Transform>(entity);
    }

    const Transform* World::TryGetTransform(ECS::Entity entity) const noexcept
    {
        return m_registry.TryGet<Transform>(entity);
    }

    bool World::SetParent(ECS::Entity child, ECS::Entity parent)
    {
        auto* child_transform = TryGetTransform(child);
        if (!child_transform) {
            m_last_error = "Child entity must be alive and have a Transform.";
            return false;
        }
        if ((m_registry.Has<RigidBody>(child) || m_registry.Has<RigidBody2D>(child)) && parent) {
            m_last_error = "Physics bodies must be root entities in the transform hierarchy.";
            return false;
        }

        if (parent) {
            if (!IsAlive(parent)) {
                m_last_error = "Parent entity is not alive.";
                return false;
            }

            std::vector<ECS::Entity> ancestry;
            auto current = parent;
            while (current) {
                if (current == child ||
                    std::find(ancestry.begin(), ancestry.end(), current) != ancestry.end()) {
                    m_last_error = "Transform hierarchy cannot contain cycles.";
                    return false;
                }
                ancestry.push_back(current);

                const auto* current_transform = TryGetTransform(current);
                if (!current_transform) {
                    m_last_error = "Parent hierarchy entities must have a Transform.";
                    return false;
                }
                current = current_transform->m_parent;
            }
        } else {
            parent = {};
        }

        child_transform->m_parent = parent;
        child_transform->m_dirty = true;
        m_last_error.clear();
        return true;
    }

    bool World::UpdateTransforms()
    {
        bool success = true;
        std::unordered_map<std::uint32_t, std::uint8_t> visit_states;
        visit_states.reserve(EntityCount());
        m_registry.Each<Transform>([this, &success, &visit_states](ECS::Entity entity, Transform&) {
            if (!UpdateTransform(entity, visit_states)) {
                success = false;
            }
        });
        return success;
    }

    bool World::AttachPhysicsWorld(Physics::PhysicsWorld& physics)
    {
        if (!physics.IsInitialized()) {
            m_last_error = "Cannot attach an uninitialized PhysicsWorld.";
            return false;
        }
        if (m_physics == &physics) {
            return true;
        }
        if (m_physics && !DetachPhysicsWorld()) {
            return false;
        }

        m_physics = &physics;
        bool success = true;
        m_registry.Each<RigidBody>([this, &success](ECS::Entity entity, RigidBody& rigid_body) {
            if (success && !CreatePhysicsBody(entity, rigid_body)) {
                success = false;
            }
        });
        if (!success) {
            const auto attach_error = m_last_error;
            DetachPhysicsWorld();
            m_last_error = attach_error;
            return false;
        }
        m_last_error.clear();
        return true;
    }

    bool World::DetachPhysicsWorld()
    {
        if (!m_physics) {
            return true;
        }

        bool success = true;
        m_registry.Each<RigidBody>([this, &success](ECS::Entity, RigidBody& rigid_body) {
            if (!rigid_body.m_handle) {
                return;
            }
            if (!m_physics->DestroyBody(rigid_body.m_handle)) {
                m_last_error = m_physics->GetLastError();
                success = false;
                return;
            }
            rigid_body.m_handle = {};
        });
        m_physics = nullptr;
        if (success) {
            m_last_error.clear();
        }
        return success;
    }

    RigidBody* World::AddRigidBody(ECS::Entity entity, const Physics::BodySettings& settings)
    {
        if (!m_physics || !m_physics->IsInitialized()) {
            m_last_error = "World must be attached to an initialized PhysicsWorld.";
            return nullptr;
        }
        if (!IsAlive(entity) || !TryGetTransform(entity)) {
            m_last_error = "RigidBody entities must be alive and have a Transform.";
            return nullptr;
        }
        if (m_registry.Has<RigidBody>(entity) || m_registry.Has<RigidBody2D>(entity)) {
            m_last_error = "Entity already has a physics body component.";
            return nullptr;
        }
        if (TryGetTransform(entity)->m_parent) {
            m_last_error = "Physics bodies must be root entities in the transform hierarchy.";
            return nullptr;
        }

        auto& rigid_body = m_registry.Emplace<RigidBody>(entity);
        rigid_body.m_settings = settings;
        if (!CreatePhysicsBody(entity, rigid_body)) {
            m_registry.Remove<RigidBody>(entity);
            return nullptr;
        }
        m_last_error.clear();
        return &rigid_body;
    }

    bool World::RemoveRigidBody(ECS::Entity entity)
    {
        auto* rigid_body = m_registry.TryGet<RigidBody>(entity);
        if (!rigid_body) {
            m_last_error = "Entity does not have a RigidBody.";
            return false;
        }
        if (m_registry.IsIterating()) {
            throw std::logic_error(
                "Structural ECS changes are not allowed during component iteration.");
        }
        if (rigid_body->m_handle && m_physics &&
            !m_physics->DestroyBody(rigid_body->m_handle)) {
            m_last_error = m_physics->GetLastError();
            return false;
        }
        const bool removed = m_registry.Remove<RigidBody>(entity);
        if (removed) {
            m_last_error.clear();
        }
        return removed;
    }

    bool World::AttachPhysics2DWorld(Physics::Physics2DWorld& physics)
    {
        if (!physics.IsInitialized()) {
            m_last_error = "Cannot attach an uninitialized Physics2DWorld.";
            return false;
        }
        if (m_physics_2d == &physics) {
            return true;
        }
        if (m_physics_2d && !DetachPhysics2DWorld()) {
            return false;
        }

        m_physics_2d = &physics;
        bool success = true;
        m_registry.Each<RigidBody2D>(
            [this, &success](ECS::Entity entity, RigidBody2D& rigid_body) {
                if (success && !CreatePhysics2DBody(entity, rigid_body)) {
                    success = false;
                }
            });
        if (!success) {
            const auto attach_error = m_last_error;
            DetachPhysics2DWorld();
            m_last_error = attach_error;
            return false;
        }
        m_last_error.clear();
        return true;
    }

    bool World::DetachPhysics2DWorld()
    {
        if (!m_physics_2d) {
            return true;
        }

        bool success = true;
        m_registry.Each<RigidBody2D>(
            [this, &success](ECS::Entity, RigidBody2D& rigid_body) {
                if (!rigid_body.m_handle) {
                    return;
                }
                if (!m_physics_2d->DestroyBody(rigid_body.m_handle)) {
                    m_last_error = m_physics_2d->GetLastError();
                    success = false;
                    return;
                }
                rigid_body.m_handle = {};
            });
        m_physics_2d = nullptr;
        if (success) {
            m_last_error.clear();
        }
        return success;
    }

    RigidBody2D* World::AddRigidBody2D(
        ECS::Entity entity,
        const Physics::Body2DSettings& settings)
    {
        if (!m_physics_2d || !m_physics_2d->IsInitialized()) {
            m_last_error = "World must be attached to an initialized Physics2DWorld.";
            return nullptr;
        }
        if (!IsAlive(entity) || !TryGetTransform(entity)) {
            m_last_error = "RigidBody2D entities must be alive and have a Transform.";
            return nullptr;
        }
        if (m_registry.Has<RigidBody2D>(entity) || m_registry.Has<RigidBody>(entity)) {
            m_last_error = "Entity already has a physics body component.";
            return nullptr;
        }
        if (TryGetTransform(entity)->m_parent) {
            m_last_error = "2D physics bodies must be root entities in the transform hierarchy.";
            return nullptr;
        }

        auto& rigid_body = m_registry.Emplace<RigidBody2D>(entity);
        rigid_body.m_settings = settings;
        if (!CreatePhysics2DBody(entity, rigid_body)) {
            m_registry.Remove<RigidBody2D>(entity);
            return nullptr;
        }
        m_last_error.clear();
        return &rigid_body;
    }

    bool World::RemoveRigidBody2D(ECS::Entity entity)
    {
        auto* rigid_body = m_registry.TryGet<RigidBody2D>(entity);
        if (!rigid_body) {
            m_last_error = "Entity does not have a RigidBody2D.";
            return false;
        }
        if (m_registry.IsIterating()) {
            throw std::logic_error(
                "Structural ECS changes are not allowed during component iteration.");
        }
        if (rigid_body->m_handle && m_physics_2d &&
            !m_physics_2d->DestroyBody(rigid_body->m_handle)) {
            m_last_error = m_physics_2d->GetLastError();
            return false;
        }
        const bool removed = m_registry.Remove<RigidBody2D>(entity);
        if (removed) {
            m_last_error.clear();
        }
        return removed;
    }

    bool World::StepPhysics(float delta_seconds)
    {
        if (!m_physics || !m_physics->IsInitialized()) {
            m_last_error = "World is not attached to an initialized PhysicsWorld.";
            return false;
        }
        if (!std::isfinite(delta_seconds) || delta_seconds < 0.0f) {
            m_last_error = "Physics delta time must be finite and non-negative.";
            return false;
        }
        if (!SyncPhysicsTransforms(true)) {
            return false;
        }
        if (!m_physics->Step(delta_seconds)) {
            m_last_error = m_physics->GetLastError();
            return false;
        }
        if (!SyncPhysicsTransforms(false)) {
            return false;
        }
        if (m_physics_2d) {
            if (!SyncPhysics2DTransforms(true)) {
                return false;
            }
            if (!m_physics_2d->Step(delta_seconds)) {
                m_last_error = m_physics_2d->GetLastError();
                return false;
            }
            if (!SyncPhysics2DTransforms(false)) {
                return false;
            }
        }
        if (!UpdateTransforms()) {
            m_last_error = "World transform hierarchy could not be updated after physics.";
            return false;
        }

        m_last_error.clear();
        return true;
    }

    bool World::CreatePhysics2DBody(ECS::Entity entity, RigidBody2D& rigid_body)
    {
        auto* transform = TryGetTransform(entity);
        if (!transform || transform->m_parent) {
            m_last_error = "RigidBody2D entities must have a root Transform.";
            return false;
        }

        const auto& rotation = transform->m_local_rotation;
        const float rotation_length_squared = glm::dot(rotation, rotation);
        if (!std::isfinite(rotation_length_squared) ||
            rotation_length_squared <= std::numeric_limits<float>::epsilon()) {
            m_last_error = "RigidBody2D Transform rotation quaternion must not be zero.";
            return false;
        }
        const auto normalized_rotation = glm::normalize(rotation);
        auto settings = rigid_body.m_settings;
        settings.position = {transform->m_local_position.x, transform->m_local_position.y};
        settings.angle = std::atan2(
            2.0f * (normalized_rotation.w * normalized_rotation.z +
                    normalized_rotation.x * normalized_rotation.y),
            1.0f - 2.0f * (normalized_rotation.y * normalized_rotation.y +
                           normalized_rotation.z * normalized_rotation.z));
        rigid_body.m_handle = m_physics_2d->CreateBody(settings);
        if (!rigid_body.m_handle) {
            m_last_error = m_physics_2d->GetLastError();
            return false;
        }
        return true;
    }

    bool World::SyncPhysics2DTransforms(bool before_step)
    {
        bool success = true;
        m_registry.Each<RigidBody2D, Transform>(
            [this, before_step, &success](
                ECS::Entity,
                RigidBody2D& rigid_body,
                Transform& transform) {
                if (!success) {
                    return;
                }

                if (before_step) {
                    if (rigid_body.m_settings.motion == Physics::Body2DMotion::Dynamic) {
                        return;
                    }
                    const auto& rotation = transform.m_local_rotation;
                    const float rotation_length_squared = glm::dot(rotation, rotation);
                    if (!std::isfinite(rotation_length_squared) ||
                        rotation_length_squared <= std::numeric_limits<float>::epsilon()) {
                        m_last_error = "RigidBody2D Transform rotation quaternion must not be zero.";
                        success = false;
                        return;
                    }
                    const auto normalized_rotation = glm::normalize(rotation);
                    const float angle = std::atan2(
                        2.0f * (normalized_rotation.w * normalized_rotation.z +
                                normalized_rotation.x * normalized_rotation.y),
                        1.0f - 2.0f * (normalized_rotation.y * normalized_rotation.y +
                                       normalized_rotation.z * normalized_rotation.z));
                    if (!m_physics_2d->SetTransform(
                            rigid_body.m_handle,
                            {transform.m_local_position.x, transform.m_local_position.y},
                            angle)) {
                        m_last_error = m_physics_2d->GetLastError();
                        success = false;
                    }
                    return;
                }

                if (rigid_body.m_settings.motion != Physics::Body2DMotion::Dynamic) {
                    return;
                }
                const auto state = m_physics_2d->GetBodyState(rigid_body.m_handle);
                if (!state) {
                    m_last_error = "Could not read the state of a World RigidBody2D.";
                    success = false;
                    return;
                }
                transform.m_local_position.x = state->position.x;
                transform.m_local_position.y = state->position.y;
                transform.m_local_rotation = glm::quat{
                    std::cos(state->angle * 0.5f),
                    0.0f,
                    0.0f,
                    std::sin(state->angle * 0.5f)
                };
                transform.m_dirty = true;
            });
        return success;
    }

    const std::string& World::GetLastError() const noexcept
    {
        return m_last_error;
    }

    bool World::CreatePhysicsBody(ECS::Entity entity, RigidBody& rigid_body)
    {
        auto* transform = TryGetTransform(entity);
        if (!transform || transform->m_parent) {
            m_last_error = "RigidBody entities must have a root Transform.";
            return false;
        }

        auto settings = rigid_body.m_settings;
        settings.position = transform->m_local_position;
        const auto rotation_length_squared =
            glm::dot(transform->m_local_rotation, transform->m_local_rotation);
        if (!std::isfinite(rotation_length_squared) ||
            rotation_length_squared <= std::numeric_limits<float>::epsilon()) {
            m_last_error = "RigidBody Transform rotation quaternion must not be zero.";
            return false;
        }
        settings.rotation = glm::normalize(transform->m_local_rotation);
        rigid_body.m_handle = m_physics->CreateBody(settings);
        if (!rigid_body.m_handle) {
            m_last_error = m_physics->GetLastError();
            return false;
        }
        return true;
    }

    bool World::SyncPhysicsTransforms(bool before_step)
    {
        bool success = true;
        m_registry.Each<RigidBody, Transform>(
            [this, before_step, &success](
                ECS::Entity,
                RigidBody& rigid_body,
                Transform& transform) {
                if (!success) {
                    return;
                }

                if (before_step) {
                    if (rigid_body.m_settings.motion == Physics::BodyMotion::Dynamic) {
                        return;
                    }
                    if (!m_physics->SetPositionAndRotation(
                            rigid_body.m_handle,
                            transform.m_local_position,
                            transform.m_local_rotation)) {
                        m_last_error = m_physics->GetLastError();
                        success = false;
                    }
                    return;
                }

                if (rigid_body.m_settings.motion != Physics::BodyMotion::Dynamic) {
                    return;
                }
                const auto state = m_physics->GetBodyState(rigid_body.m_handle);
                if (!state) {
                    m_last_error = "Could not read the state of a World RigidBody.";
                    success = false;
                    return;
                }
                transform.m_local_position = state->position;
                transform.m_local_rotation = state->rotation;
                transform.m_dirty = true;
            });
        return success;
    }

    bool World::UpdateTransform(
        ECS::Entity entity,
        std::unordered_map<std::uint32_t, std::uint8_t>& visit_states)
    {
        auto* transform = TryGetTransform(entity);
        if (!transform) {
            return false;
        }

        const auto state = visit_states.find(entity.index);
        if (state != visit_states.end()) {
            if (state->second == 1) {
                return false;
            }
            if (state->second == 2) {
                return true;
            }
        }
        visit_states[entity.index] = 1;

        Transform* parent_transform = nullptr;
        std::uint64_t parent_world_version = 0;
        if (transform->m_parent) {
            parent_transform = TryGetTransform(transform->m_parent);
            if (!parent_transform || !UpdateTransform(transform->m_parent, visit_states)) {
                visit_states[entity.index] = 0;
                return false;
            }
            parent_world_version = parent_transform->m_world_version;
        }

        if (transform->m_dirty || transform->m_parent_world_version != parent_world_version) {
            const auto local_matrix =
                glm::translate(glm::mat4(1.0f), transform->m_local_position) *
                glm::mat4_cast(transform->m_local_rotation) *
                glm::scale(glm::mat4(1.0f), transform->m_local_scale);
            transform->m_world_matrix = parent_transform
                ? parent_transform->m_world_matrix * local_matrix
                : local_matrix;
            transform->m_parent_world_version = parent_world_version;
            ++transform->m_world_version;
            transform->m_dirty = false;
        }
        visit_states[entity.index] = 2;
        return true;
    }

    ECS::Registry& World::GetRegistry() noexcept
    {
        return m_registry;
    }

    const ECS::Registry& World::GetRegistry() const noexcept
    {
        return m_registry;
    }

} // namespace Stratium
