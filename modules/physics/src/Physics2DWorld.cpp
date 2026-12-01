#include "StratiumEngine/Physics/Physics2DWorld.hpp"

#include <Box2D/Box2D.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>
#include <vector>

namespace Stratium::Physics {
namespace {

    bool IsFinite(const glm::vec2& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y);
    }

    b2BodyType ToBox2D(Body2DMotion motion)
    {
        switch (motion) {
        case Body2DMotion::Static: return b2_staticBody;
        case Body2DMotion::Kinematic: return b2_kinematicBody;
        case Body2DMotion::Dynamic: return b2_dynamicBody;
        }
        return b2_staticBody;
    }

} // namespace

    class Physics2DWorld::Impl {
    public:
        struct BodySlot {
            b2Body* body = nullptr;
            std::uint32_t generation = 0;
            bool occupied = false;
        };

        bool Initialize(const Physics2DConfig& config)
        {
            if (world) {
                error = "2D physics world is already initialized.";
                return false;
            }
            if (!IsFinite(config.gravity) || !std::isfinite(config.fixed_timestep) ||
                config.fixed_timestep <= 0.0f || config.max_substeps == 0 ||
                config.velocity_iterations <= 0 || config.position_iterations <= 0 ||
                !std::isfinite(config.fixed_timestep * static_cast<float>(config.max_substeps))) {
                error = "2D physics configuration contains invalid values.";
                return false;
            }

            try {
                world = std::make_unique<b2World>(b2Vec2(config.gravity.x, config.gravity.y));
            } catch (const std::exception& exception) {
                error = std::string("Failed to initialize Box2D: ") + exception.what();
                return false;
            }
            settings = config;
            accumulator = 0.0f;
            slots.clear();
            free_slots.clear();
            error.clear();
            return true;
        }

        void Shutdown()
        {
            if (world) {
                for (auto& slot : slots) {
                    if (slot.occupied && slot.body) {
                        world->DestroyBody(slot.body);
                        slot.body = nullptr;
                        slot.occupied = false;
                    }
                }
            }
            world.reset();
            slots.clear();
            free_slots.clear();
            accumulator = 0.0f;
        }

        bool Step(float delta_seconds)
        {
            if (!world) {
                error = "2D physics world is not initialized.";
                return false;
            }
            if (!std::isfinite(delta_seconds) || delta_seconds < 0.0f) {
                error = "2D physics delta time must be finite and non-negative.";
                return false;
            }

            const float max_accumulated = settings.fixed_timestep *
                static_cast<float>(settings.max_substeps);
            if (!std::isfinite(max_accumulated)) {
                error = "2D physics timestep and substep configuration overflow.";
                return false;
            }
            accumulator = std::min(accumulator + delta_seconds, max_accumulated);
            std::uint32_t steps = 0;
            while (accumulator >= settings.fixed_timestep && steps < settings.max_substeps) {
                world->Step(
                    settings.fixed_timestep,
                    settings.velocity_iterations,
                    settings.position_iterations);
                accumulator -= settings.fixed_timestep;
                ++steps;
            }
            error.clear();
            return true;
        }

        Body2DHandle CreateBody(const Body2DSettings& body_settings)
        {
            if (!world) {
                error = "2D physics world is not initialized.";
                return {};
            }
            if (!IsFinite(body_settings.position) || !std::isfinite(body_settings.angle) ||
                !std::isfinite(body_settings.density) || !std::isfinite(body_settings.friction) ||
                !std::isfinite(body_settings.restitution) ||
                !std::isfinite(body_settings.gravity_scale) ||
                body_settings.density < 0.0f || body_settings.friction < 0.0f ||
                body_settings.restitution < 0.0f || body_settings.restitution > 1.0f ||
                body_settings.gravity_scale < 0.0f ||
                (body_settings.motion != Body2DMotion::Static &&
                 body_settings.motion != Body2DMotion::Kinematic &&
                 body_settings.motion != Body2DMotion::Dynamic) ||
                (body_settings.motion == Body2DMotion::Dynamic && body_settings.density <= 0.0f)) {
                error = "2D body settings contain invalid values.";
                return {};
            }

            b2BodyDef body_definition;
            body_definition.type = ToBox2D(body_settings.motion);
            body_definition.position.Set(body_settings.position.x, body_settings.position.y);
            body_definition.angle = body_settings.angle;
            body_definition.fixedRotation = body_settings.fixed_rotation;
            body_definition.gravityScale = body_settings.gravity_scale;
            b2Body* body = world->CreateBody(&body_definition);
            if (!body) {
                error = "Box2D could not create the requested body.";
                return {};
            }

            b2FixtureDef fixture_definition;
            fixture_definition.density = body_settings.density;
            fixture_definition.friction = body_settings.friction;
            fixture_definition.restitution = body_settings.restitution;

            b2PolygonShape box;
            b2CircleShape circle;
            switch (body_settings.shape) {
            case Shape2DType::Box:
                if (!IsFinite(body_settings.half_extents) ||
                    body_settings.half_extents.x <= 0.0f || body_settings.half_extents.y <= 0.0f) {
                    world->DestroyBody(body);
                    error = "2D box half-extents must be finite and positive.";
                    return {};
                }
                box.SetAsBox(body_settings.half_extents.x, body_settings.half_extents.y);
                fixture_definition.shape = &box;
                break;
            case Shape2DType::Circle:
                if (!std::isfinite(body_settings.radius) || body_settings.radius <= 0.0f) {
                    world->DestroyBody(body);
                    error = "2D circle radius must be finite and positive.";
                    return {};
                }
                circle.m_radius = body_settings.radius;
                fixture_definition.shape = &circle;
                break;
            default:
                world->DestroyBody(body);
                error = "Unsupported 2D physics shape type.";
                return {};
            }
            if (!body->CreateFixture(&fixture_definition)) {
                world->DestroyBody(body);
                error = "Box2D could not create the requested body fixture.";
                return {};
            }

            std::uint32_t slot_index;
            if (free_slots.empty()) {
                if (slots.size() >= Body2DHandle::InvalidIndex) {
                    world->DestroyBody(body);
                    error = "2D physics body handle capacity has been exhausted.";
                    return {};
                }
                slot_index = static_cast<std::uint32_t>(slots.size());
                slots.emplace_back();
            } else {
                slot_index = free_slots.back();
                free_slots.pop_back();
            }
            auto& slot = slots[slot_index];
            slot.body = body;
            slot.generation = NextGeneration();
            slot.occupied = true;
            error.clear();
            return {slot_index, slot.generation};
        }

        bool DestroyBody(Body2DHandle handle)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !world) {
                error = "Invalid or expired 2D physics body handle.";
                return false;
            }
            world->DestroyBody(slot->body);
            slot->body = nullptr;
            slot->occupied = false;
            free_slots.push_back(handle.index);
            error.clear();
            return true;
        }

        std::optional<Body2DState> GetBodyState(Body2DHandle handle) const
        {
            const auto* slot = GetSlot(handle);
            if (!slot || !world) {
                return std::nullopt;
            }
            const b2Vec2 position = slot->body->GetPosition();
            const b2Vec2 velocity = slot->body->GetLinearVelocity();
            return Body2DState{
                {position.x, position.y},
                slot->body->GetAngle(),
                {velocity.x, velocity.y},
                slot->body->GetAngularVelocity(),
                slot->body->IsAwake()
            };
        }

        bool SetTransform(Body2DHandle handle, const glm::vec2& position, float angle)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !world || !IsFinite(position) || !std::isfinite(angle)) {
                error = "Invalid 2D body handle, position, or angle.";
                return false;
            }
            slot->body->SetTransform(b2Vec2(position.x, position.y), angle);
            error.clear();
            return true;
        }

        bool SetLinearVelocity(Body2DHandle handle, const glm::vec2& velocity)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !world || !IsFinite(velocity)) {
                error = "Invalid 2D body handle or linear velocity.";
                return false;
            }
            slot->body->SetLinearVelocity(b2Vec2(velocity.x, velocity.y));
            error.clear();
            return true;
        }

        bool ApplyLinearImpulse(Body2DHandle handle, const glm::vec2& impulse)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !world || !IsFinite(impulse)) {
                error = "Invalid 2D body handle or linear impulse.";
                return false;
            }
            slot->body->ApplyLinearImpulseToCenter(b2Vec2(impulse.x, impulse.y), true);
            error.clear();
            return true;
        }

        BodySlot* GetSlot(Body2DHandle handle)
        {
            if (handle.index >= slots.size()) {
                return nullptr;
            }
            auto& slot = slots[handle.index];
            return slot.occupied && slot.generation == handle.generation ? &slot : nullptr;
        }

        const BodySlot* GetSlot(Body2DHandle handle) const
        {
            if (handle.index >= slots.size()) {
                return nullptr;
            }
            const auto& slot = slots[handle.index];
            return slot.occupied && slot.generation == handle.generation ? &slot : nullptr;
        }

        std::uint32_t NextGeneration()
        {
            const auto generation = next_generation++;
            if (next_generation == 0) {
                next_generation = 1;
            }
            return generation;
        }

        std::unique_ptr<b2World> world;
        Physics2DConfig settings;
        std::vector<BodySlot> slots;
        std::vector<std::uint32_t> free_slots;
        std::uint32_t next_generation = 1;
        float accumulator = 0.0f;
        std::string error;
    };

    Physics2DWorld::Physics2DWorld() : m_impl(std::make_unique<Impl>()) {}
    Physics2DWorld::~Physics2DWorld() { Shutdown(); }

    bool Physics2DWorld::Initialize(const Physics2DConfig& config) { return m_impl->Initialize(config); }
    void Physics2DWorld::Shutdown() { m_impl->Shutdown(); }
    bool Physics2DWorld::Step(float delta_seconds) { return m_impl->Step(delta_seconds); }
    Body2DHandle Physics2DWorld::CreateBody(const Body2DSettings& settings)
    {
        return m_impl->CreateBody(settings);
    }
    bool Physics2DWorld::DestroyBody(Body2DHandle body) { return m_impl->DestroyBody(body); }
    std::optional<Body2DState> Physics2DWorld::GetBodyState(Body2DHandle body) const
    {
        return m_impl->GetBodyState(body);
    }
    bool Physics2DWorld::SetTransform(Body2DHandle body, const glm::vec2& position, float angle)
    {
        return m_impl->SetTransform(body, position, angle);
    }
    bool Physics2DWorld::SetLinearVelocity(Body2DHandle body, const glm::vec2& velocity)
    {
        return m_impl->SetLinearVelocity(body, velocity);
    }
    bool Physics2DWorld::ApplyLinearImpulse(Body2DHandle body, const glm::vec2& impulse)
    {
        return m_impl->ApplyLinearImpulse(body, impulse);
    }
    bool Physics2DWorld::IsInitialized() const { return m_impl && m_impl->world != nullptr; }
    const std::string& Physics2DWorld::GetLastError() const { return m_impl->error; }

} // namespace Stratium::Physics
