#pragma once

#include "StratiumEngine/Physics/Physics2DWorld.hpp"

namespace Stratium {

    class World;
    class SceneSerializer;

    class RigidBody2D {
    public:
        const Physics::Body2DSettings& GetSettings() const noexcept { return m_settings; }
        Physics::Body2DHandle GetHandle() const noexcept { return m_handle; }

    private:
        friend class World;
        friend class SceneSerializer;

        Physics::Body2DSettings m_settings;
        Physics::Body2DHandle m_handle;
    };

} // namespace Stratium
