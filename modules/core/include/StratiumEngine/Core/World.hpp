#pragma once

#include "StratiumEngine/Core/RigidBody.hpp"
#include "StratiumEngine/Core/RigidBody2D.hpp"
#include "StratiumEngine/Core/EntityName.hpp"
#include "StratiumEngine/Core/LuaScriptComponent.hpp"
#include "StratiumEngine/Core/Transform.hpp"
#include "StratiumEngine/ECS/Registry.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Stratium {

    class SceneSerializer;

    namespace Physics {
        class PhysicsWorld;
    }

    class World {
    public:
        enum class scene_type {
            two_dimensional,
            three_dimensional
        };

        ~World();

        ECS::Entity CreateEntity(std::string name = {});
        bool DestroyEntity(ECS::Entity entity);
        bool Clear();
        bool IsAlive(ECS::Entity entity) const noexcept;
        std::size_t EntityCount() const noexcept;
        bool SetEntityName(ECS::Entity entity, std::string name);
        std::string_view GetEntityName(ECS::Entity entity) const noexcept;

        Transform& AddTransform(ECS::Entity entity);
        Transform* TryGetTransform(ECS::Entity entity) noexcept;
        const Transform* TryGetTransform(ECS::Entity entity) const noexcept;
        bool SetParent(ECS::Entity child, ECS::Entity parent);
        bool UpdateTransforms();
        scene_type get_scene_type() const noexcept;
        void set_scene_type(scene_type type) noexcept;

        bool AttachPhysicsWorld(Physics::PhysicsWorld& physics);
        bool DetachPhysicsWorld();
        RigidBody* AddRigidBody(ECS::Entity entity, const Physics::BodySettings& settings);
        bool RemoveRigidBody(ECS::Entity entity);
        bool AttachPhysics2DWorld(Physics::Physics2DWorld& physics);
        bool DetachPhysics2DWorld();
        RigidBody2D* AddRigidBody2D(ECS::Entity entity, const Physics::Body2DSettings& settings);
        bool RemoveRigidBody2D(ECS::Entity entity);
        bool StepPhysics(float delta_seconds);
        const std::string& GetLastError() const noexcept;

        ECS::Registry& GetRegistry() noexcept;
        const ECS::Registry& GetRegistry() const noexcept;

    private:
        friend class SceneSerializer;

        bool UpdateTransform(
            ECS::Entity entity,
            std::unordered_map<std::uint32_t, std::uint8_t>& visit_states);
        bool CreatePhysicsBody(ECS::Entity entity, RigidBody& rigid_body);
        bool SyncPhysicsTransforms(bool before_step);
        bool CreatePhysics2DBody(ECS::Entity entity, RigidBody2D& rigid_body);
        bool SyncPhysics2DTransforms(bool before_step);

        ECS::Registry m_registry;
        Physics::PhysicsWorld* m_physics = nullptr;
        Physics::Physics2DWorld* m_physics_2d = nullptr;
        std::string m_last_error;
        scene_type m_scene_type = scene_type::two_dimensional;
    };

} // namespace Stratium
