#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Stratium::Physics {

    enum class BodyMotion : std::uint8_t {
        Static,
        Kinematic,
        Dynamic
    };

    enum class ShapeType : std::uint8_t {
        Box,
        Sphere
    };

    struct BodyHandle {
        static constexpr std::uint32_t InvalidIndex = UINT32_MAX;

        std::uint32_t index = InvalidIndex;
        std::uint32_t generation = 0;

        explicit operator bool() const { return index != InvalidIndex; }
    };

    struct BodySettings {
        ShapeType shape = ShapeType::Box;
        BodyMotion motion = BodyMotion::Static;
        glm::vec3 position{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 half_extents{0.5f};
        float radius = 0.5f;
        float mass = 1.0f;
        float friction = 0.2f;
        float restitution = 0.0f;
    };

    struct PhysicsConfig {
        glm::vec3 gravity{0.0f, -9.81f, 0.0f};
        float fixed_timestep = 1.0f / 60.0f;
        std::uint32_t max_substeps = 4;
        std::uint32_t max_bodies = 65536;
        std::uint32_t max_body_pairs = 65536;
        std::uint32_t max_contact_constraints = 10240;
        std::uint32_t worker_threads = 0;
        std::size_t temporary_memory_bytes = 10 * 1024 * 1024;
    };

    struct BodyState {
        glm::vec3 position{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 linear_velocity{0.0f};
        bool is_active = false;
    };

    struct RayCastHit {
        BodyHandle body;
        glm::vec3 position{0.0f};
        float distance = 0.0f;
    };

    enum class ContactEventType : std::uint8_t {
        Begin,
        End
    };

    struct ContactEvent {
        ContactEventType type = ContactEventType::Begin;
        BodyHandle first;
        BodyHandle second;
    };

    struct ContactEventBatch {
        std::vector<ContactEvent> events;
        bool overflowed = false;
    };

    class PhysicsWorld {
    public:
        PhysicsWorld();
        ~PhysicsWorld();

        PhysicsWorld(const PhysicsWorld&) = delete;
        PhysicsWorld& operator=(const PhysicsWorld&) = delete;
        PhysicsWorld(PhysicsWorld&&) = delete;
        PhysicsWorld& operator=(PhysicsWorld&&) = delete;

        bool Initialize(const PhysicsConfig& config = {});
        void Shutdown();
        bool Step(float delta_seconds);

        BodyHandle CreateBody(const BodySettings& settings);
        bool DestroyBody(BodyHandle body);
        std::optional<BodyState> GetBodyState(BodyHandle body) const;
        std::optional<RayCastHit> RayCast(
            const glm::vec3& origin, const glm::vec3& direction,
            float max_distance);
        ContactEventBatch ConsumeContactEvents();
        bool SetPositionAndRotation(
            BodyHandle body,
            const glm::vec3& position,
            const glm::quat& rotation);
        bool SetLinearVelocity(BodyHandle body, const glm::vec3& velocity);
        bool AddImpulse(BodyHandle body, const glm::vec3& impulse);

        bool IsInitialized() const;
        const std::string& GetLastError() const;

    private:
        class Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Physics
