#pragma once

#include "StratiumEngine/Physics/PhysicsWorld.hpp"

namespace Stratium {

    class World;

    class RigidBody {
    public:
        const Physics::BodySettings& GetSettings() const noexcept { return m_settings; }
        Physics::BodyHandle GetHandle() const noexcept { return m_handle; }

    private:
        friend class World;

        Physics::BodySettings m_settings;
        Physics::BodyHandle m_handle;
    };

} // namespace Stratium
