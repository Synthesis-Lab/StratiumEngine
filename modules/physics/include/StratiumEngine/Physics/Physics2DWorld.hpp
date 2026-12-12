#pragma once

#include <glm/vec2.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Stratium::Physics {

    enum class Body2DMotion : std::uint8_t {
        Static,
        Kinematic,
        Dynamic
    };

    enum class Shape2DType : std::uint8_t {
        Box,
        Circle
    };

    struct Body2DHandle {
        static constexpr std::uint32_t InvalidIndex = UINT32_MAX;

        std::uint32_t index = InvalidIndex;
        std::uint32_t generation = 0;

        explicit operator bool() const { return index != InvalidIndex; }
    };

    struct Body2DSettings {
        Shape2DType shape = Shape2DType::Box;
        Body2DMotion motion = Body2DMotion::Static;
        glm::vec2 position{0.0f};
        float angle = 0.0f;
        glm::vec2 half_extents{0.5f};
        float radius = 0.5f;
        float density = 1.0f;
        float friction = 0.2f;
        float restitution = 0.0f;
        float gravity_scale = 1.0f;
        bool fixed_rotation = false;
    };

    struct Physics2DConfig {
        glm::vec2 gravity{0.0f, -9.81f};
        float fixed_timestep = 1.0f / 60.0f;
        std::uint32_t max_substeps = 4;
        std::int32_t velocity_iterations = 8;
        std::int32_t position_iterations = 3;
    };

    struct Body2DState {
        glm::vec2 position{0.0f};
        float angle = 0.0f;
        glm::vec2 linear_velocity{0.0f};
        float angular_velocity = 0.0f;
        bool is_active = false;
    };

    struct RayCast2DHit {
        Body2DHandle body;
        glm::vec2 position{0.0f};
        glm::vec2 normal{0.0f};
        float distance = 0.0f;
    };

    enum class Contact2DEventType : std::uint8_t {
        Begin,
        End
    };

    struct Contact2DEvent {
        Contact2DEventType type = Contact2DEventType::Begin;
        Body2DHandle first;
        Body2DHandle second;
    };

    struct Contact2DEventBatch {
        std::vector<Contact2DEvent> events;
        bool overflowed = false;
    };

    class Physics2DWorld {
    public:
        Physics2DWorld();
        ~Physics2DWorld();

        Physics2DWorld(const Physics2DWorld&) = delete;
        Physics2DWorld& operator=(const Physics2DWorld&) = delete;
        Physics2DWorld(Physics2DWorld&&) = delete;
        Physics2DWorld& operator=(Physics2DWorld&&) = delete;

        bool Initialize(const Physics2DConfig& config = {});
        void Shutdown();
        bool Step(float delta_seconds);

        Body2DHandle CreateBody(const Body2DSettings& settings);
        bool DestroyBody(Body2DHandle body);
        std::optional<Body2DState> GetBodyState(Body2DHandle body) const;
        std::optional<RayCast2DHit> RayCast(
            const glm::vec2& origin, const glm::vec2& direction,
            float max_distance);
        Contact2DEventBatch ConsumeContactEvents();
        bool SetTransform(Body2DHandle body, const glm::vec2& position, float angle);
        bool SetLinearVelocity(Body2DHandle body, const glm::vec2& velocity);
        bool ApplyLinearImpulse(Body2DHandle body, const glm::vec2& impulse);

        bool IsInitialized() const;
        const std::string& GetLastError() const;

    private:
        class Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Physics
