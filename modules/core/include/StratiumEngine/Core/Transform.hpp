#pragma once

#include "StratiumEngine/ECS/Entity.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>

namespace Stratium {

    class World;

    class Transform {
    public:
        const glm::vec3& GetLocalPosition() const noexcept { return m_local_position; }
        const glm::quat& GetLocalRotation() const noexcept { return m_local_rotation; }
        const glm::vec3& GetLocalScale() const noexcept { return m_local_scale; }
        const glm::mat4& GetWorldMatrix() const noexcept { return m_world_matrix; }
        ECS::Entity GetParent() const noexcept { return m_parent; }

        void SetLocalPosition(const glm::vec3& position) noexcept
        {
            m_local_position = position;
            m_dirty = true;
        }

        void SetLocalRotation(const glm::quat& rotation) noexcept
        {
            m_local_rotation = rotation;
            m_dirty = true;
        }

        void SetLocalScale(const glm::vec3& scale) noexcept
        {
            m_local_scale = scale;
            m_dirty = true;
        }

    private:
        friend class World;

        glm::vec3 m_local_position{0.0f};
        glm::quat m_local_rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 m_local_scale{1.0f};
        glm::mat4 m_world_matrix{1.0f};
        ECS::Entity m_parent{};
        std::uint64_t m_world_version = 0;
        std::uint64_t m_parent_world_version = 0;
        bool m_dirty = true;
    };

} // namespace Stratium
