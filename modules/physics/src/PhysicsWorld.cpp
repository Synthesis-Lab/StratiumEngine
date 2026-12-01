#include "StratiumEngine/Physics/PhysicsWorld.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace Stratium::Physics {
namespace {

    constexpr JPH::ObjectLayer StaticObjectLayer = 0;
    constexpr JPH::ObjectLayer MovingObjectLayer = 1;
    constexpr JPH::BroadPhaseLayer StaticBroadPhaseLayer{0};
    constexpr JPH::BroadPhaseLayer MovingBroadPhaseLayer{1};

    class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
    public:
        JPH::uint GetNumBroadPhaseLayers() const override
        {
            return 2;
        }

        JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override
        {
            return layer == StaticObjectLayer ? StaticBroadPhaseLayer : MovingBroadPhaseLayer;
        }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
        const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override
        {
            return layer == StaticBroadPhaseLayer ? "Static" : "Moving";
        }
#endif
    };

    class ObjectVsBroadPhaseFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
    public:
        bool ShouldCollide(JPH::ObjectLayer object_layer, JPH::BroadPhaseLayer broad_phase_layer) const override
        {
            return object_layer == MovingObjectLayer || broad_phase_layer == MovingBroadPhaseLayer;
        }
    };

    class ObjectLayerPairFilter final : public JPH::ObjectLayerPairFilter {
    public:
        bool ShouldCollide(JPH::ObjectLayer first, JPH::ObjectLayer second) const override
        {
            return first == MovingObjectLayer || second == MovingObjectLayer;
        }
    };

    void EnsureJoltInitialized()
    {
        static std::once_flag initialized;
        static JPH::Factory factory;
        std::call_once(initialized, [] {
            JPH::RegisterDefaultAllocator();
            JPH::Factory::sInstance = &factory;
            JPH::RegisterTypes();
        });
    }

    JPH::Vec3 ToJolt(const glm::vec3& value)
    {
        return {value.x, value.y, value.z};
    }

    JPH::Quat ToJolt(const glm::quat& value)
    {
        const auto normalized = glm::normalize(value);
        return {normalized.x, normalized.y, normalized.z, normalized.w};
    }

    glm::vec3 ToGlm(const JPH::RVec3& value)
    {
        return {static_cast<float>(value.GetX()), static_cast<float>(value.GetY()), static_cast<float>(value.GetZ())};
    }

    glm::quat ToGlm(const JPH::Quat& value)
    {
        return {value.GetW(), value.GetX(), value.GetY(), value.GetZ()};
    }

    bool IsFinite(const glm::vec3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

} // namespace

    class PhysicsWorld::Impl {
    public:
        struct BodySlot {
            JPH::BodyID id;
            std::uint32_t generation = 1;
            bool occupied = false;
        };

        bool Initialize(const PhysicsConfig& config)
        {
            if (system) {
                error = "Physics world is already initialized.";
                return false;
            }
            if (!IsFinite(config.gravity) || !std::isfinite(config.fixed_timestep) ||
                config.fixed_timestep <= 0.0f || config.max_substeps == 0 ||
                config.max_bodies == 0 || config.max_body_pairs == 0 ||
                config.max_contact_constraints == 0 || config.temporary_memory_bytes == 0) {
                error = "Physics configuration contains invalid values.";
                return false;
            }

            try {
                EnsureJoltInitialized();
                allocator = std::make_unique<JPH::TempAllocatorImpl>(config.temporary_memory_bytes);
                const auto hardware_threads = std::max(1u, std::thread::hardware_concurrency());
                const auto default_workers = std::min(8u, hardware_threads > 1 ? hardware_threads - 1 : 1u);
                const auto workers = config.worker_threads == 0 ? default_workers : config.worker_threads;
                jobs = std::make_unique<JPH::JobSystemThreadPool>(
                    JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, workers);
                system = std::make_unique<JPH::PhysicsSystem>();
                system->Init(config.max_bodies, 0, config.max_body_pairs, config.max_contact_constraints,
                             broad_phase_layers, object_vs_broad_phase_filter, object_layer_pair_filter);
                system->SetGravity(ToJolt(config.gravity));
                settings = config;
                slots.clear();
                free_slots.clear();
                accumulator = 0.0f;
                error.clear();
                error.clear();
                return true;
            } catch (const std::exception& exception) {
                error = std::string("Failed to initialize Jolt Physics: ") + exception.what();
            } catch (...) {
                error = "Failed to initialize Jolt Physics due to an unknown error.";
            }

            system.reset();
            jobs.reset();
            allocator.reset();
            return false;
        }

        void Shutdown()
        {
            if (system) {
                auto& body_interface = system->GetBodyInterface();
                for (auto& slot : slots) {
                    if (slot.occupied) {
                        body_interface.RemoveBody(slot.id);
                        body_interface.DestroyBody(slot.id);
                        slot.occupied = false;
                    }
                }
            }
            system.reset();
            jobs.reset();
            allocator.reset();
            slots.clear();
            free_slots.clear();
            accumulator = 0.0f;
        }

        bool Step(float delta_seconds)
        {
            if (!system) {
                error = "Physics world is not initialized.";
                return false;
            }
            if (!std::isfinite(delta_seconds) || delta_seconds < 0.0f) {
                error = "Physics delta time must be finite and non-negative.";
                return false;
            }

            accumulator = std::min(accumulator + delta_seconds,
                                   settings.fixed_timestep * static_cast<float>(settings.max_substeps));
            std::uint32_t steps = 0;
            while (accumulator >= settings.fixed_timestep && steps < settings.max_substeps) {
                if (system->Update(settings.fixed_timestep, 1, allocator.get(), jobs.get()) !=
                    JPH::EPhysicsUpdateError::None) {
                    error = "Jolt Physics update failed.";
                    return false;
                }
                accumulator -= settings.fixed_timestep;
                ++steps;
            }
            error.clear();
            return true;
        }

        BodyHandle CreateBody(const BodySettings& body_settings)
        {
            if (!system) {
                error = "Physics world is not initialized.";
                return {};
            }
            if (!IsFinite(body_settings.position) || !std::isfinite(body_settings.rotation.w) ||
                !std::isfinite(body_settings.rotation.x) || !std::isfinite(body_settings.rotation.y) ||
                !std::isfinite(body_settings.rotation.z) || !std::isfinite(body_settings.friction) ||
                !std::isfinite(body_settings.restitution) || body_settings.friction < 0.0f ||
                body_settings.restitution < 0.0f || body_settings.restitution > 1.0f ||
                (body_settings.motion == BodyMotion::Dynamic &&
                 (!std::isfinite(body_settings.mass) || body_settings.mass <= 0.0f))) {
                error = "Body settings contain invalid values.";
                return {};
            }
            const auto rotation_length_squared = body_settings.rotation.w * body_settings.rotation.w +
                body_settings.rotation.x * body_settings.rotation.x +
                body_settings.rotation.y * body_settings.rotation.y +
                body_settings.rotation.z * body_settings.rotation.z;
            if (!std::isfinite(rotation_length_squared) ||
                rotation_length_squared <= std::numeric_limits<float>::epsilon()) {
                error = "Body rotation quaternion must not be zero.";
                return {};
            }

            JPH::ShapeRefC shape;
            if (body_settings.shape == ShapeType::Box) {
                if (!IsFinite(body_settings.half_extents) || body_settings.half_extents.x <= 0.0f ||
                    body_settings.half_extents.y <= 0.0f || body_settings.half_extents.z <= 0.0f) {
                    error = "Box half-extents must be finite and positive.";
                    return {};
                }
                const auto result = JPH::BoxShapeSettings(ToJolt(body_settings.half_extents)).Create();
                if (result.HasError()) {
                    error = result.GetError().c_str();
                    return {};
                }
                shape = result.Get();
            } else if (body_settings.shape == ShapeType::Sphere) {
                if (!std::isfinite(body_settings.radius) || body_settings.radius <= 0.0f) {
                    error = "Sphere radius must be finite and positive.";
                    return {};
                }
                const auto result = JPH::SphereShapeSettings(body_settings.radius).Create();
                if (result.HasError()) {
                    error = result.GetError().c_str();
                    return {};
                }
                shape = result.Get();
            } else {
                error = "Unsupported physics shape type.";
                return {};
            }

            const auto motion_type = body_settings.motion == BodyMotion::Static ? JPH::EMotionType::Static :
                                     body_settings.motion == BodyMotion::Kinematic ? JPH::EMotionType::Kinematic :
                                                                                     JPH::EMotionType::Dynamic;
            const auto object_layer = body_settings.motion == BodyMotion::Static
                ? StaticObjectLayer : MovingObjectLayer;
            JPH::BodyCreationSettings creation_settings(shape,
                JPH::RVec3(body_settings.position.x, body_settings.position.y, body_settings.position.z),
                ToJolt(body_settings.rotation), motion_type, object_layer);
            creation_settings.mFriction = body_settings.friction;
            creation_settings.mRestitution = body_settings.restitution;
            if (body_settings.motion == BodyMotion::Dynamic) {
                creation_settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                creation_settings.mMassPropertiesOverride.mMass = body_settings.mass;
            }

            auto& body_interface = system->GetBodyInterface();
            const auto id = body_interface.CreateAndAddBody(creation_settings,
                body_settings.motion == BodyMotion::Static ? JPH::EActivation::DontActivate
                                                           : JPH::EActivation::Activate);
            if (id.IsInvalid()) {
                error = "Jolt could not create the requested rigid body.";
                return {};
            }

            std::uint32_t slot_index;
            if (free_slots.empty()) {
                slot_index = static_cast<std::uint32_t>(slots.size());
                slots.emplace_back();
            } else {
                slot_index = free_slots.back();
                free_slots.pop_back();
            }
            auto& slot = slots[slot_index];
            slot.id = id;
            slot.occupied = true;
            error.clear();
            return {slot_index, slot.generation};
        }

        bool DestroyBody(BodyHandle handle)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !system) {
                error = "Invalid or expired physics body handle.";
                return false;
            }
            auto& body_interface = system->GetBodyInterface();
            body_interface.RemoveBody(slot->id);
            body_interface.DestroyBody(slot->id);
            slot->occupied = false;
            ++slot->generation;
            if (slot->generation == 0) {
                ++slot->generation;
            }
            free_slots.push_back(handle.index);
            error.clear();
            return true;
        }

        std::optional<BodyState> GetBodyState(BodyHandle handle) const
        {
            const auto* slot = GetSlot(handle);
            if (!slot || !system) {
                return std::nullopt;
            }
            const auto& body_interface = system->GetBodyInterface();
            const auto position = body_interface.GetPosition(slot->id);
            const auto rotation = body_interface.GetRotation(slot->id);
            const auto velocity = body_interface.GetLinearVelocity(slot->id);
            return BodyState{
                ToGlm(position),
                ToGlm(rotation),
                {velocity.GetX(), velocity.GetY(), velocity.GetZ()},
                body_interface.IsActive(slot->id)
            };
        }

        bool SetPositionAndRotation(
            BodyHandle handle,
            const glm::vec3& position,
            const glm::quat& rotation)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !system || !IsFinite(position) ||
                !std::isfinite(rotation.w) || !std::isfinite(rotation.x) ||
                !std::isfinite(rotation.y) || !std::isfinite(rotation.z)) {
                error = "Invalid body handle, position, or rotation.";
                return false;
            }
            const auto rotation_length_squared = rotation.w * rotation.w +
                rotation.x * rotation.x + rotation.y * rotation.y + rotation.z * rotation.z;
            if (!std::isfinite(rotation_length_squared) ||
                rotation_length_squared <= std::numeric_limits<float>::epsilon()) {
                error = "Body rotation quaternion must not be zero.";
                return false;
            }

            system->GetBodyInterface().SetPositionAndRotation(
                slot->id,
                JPH::RVec3(position.x, position.y, position.z),
                ToJolt(glm::normalize(rotation)),
                JPH::EActivation::Activate);
            error.clear();
            return true;
        }

        bool SetLinearVelocity(BodyHandle handle, const glm::vec3& velocity)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !system || !IsFinite(velocity)) {
                error = "Invalid body handle or linear velocity.";
                return false;
            }
            system->GetBodyInterface().SetLinearVelocity(slot->id, ToJolt(velocity));
            error.clear();
            return true;
        }

        bool AddImpulse(BodyHandle handle, const glm::vec3& impulse)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !system || !IsFinite(impulse)) {
                error = "Invalid body handle or impulse.";
                return false;
            }
            system->GetBodyInterface().AddImpulse(slot->id, ToJolt(impulse));
            error.clear();
            return true;
        }

        BodySlot* GetSlot(BodyHandle handle)
        {
            if (handle.index >= slots.size()) {
                return nullptr;
            }
            auto& slot = slots[handle.index];
            return slot.occupied && slot.generation == handle.generation ? &slot : nullptr;
        }

        const BodySlot* GetSlot(BodyHandle handle) const
        {
            if (handle.index >= slots.size()) {
                return nullptr;
            }
            const auto& slot = slots[handle.index];
            return slot.occupied && slot.generation == handle.generation ? &slot : nullptr;
        }

        BroadPhaseLayers broad_phase_layers;
        ObjectVsBroadPhaseFilter object_vs_broad_phase_filter;
        ObjectLayerPairFilter object_layer_pair_filter;
        std::unique_ptr<JPH::TempAllocatorImpl> allocator;
        std::unique_ptr<JPH::JobSystemThreadPool> jobs;
        std::unique_ptr<JPH::PhysicsSystem> system;
        PhysicsConfig settings;
        std::vector<BodySlot> slots;
        std::vector<std::uint32_t> free_slots;
        float accumulator = 0.0f;
        std::string error;
    };

    PhysicsWorld::PhysicsWorld() : m_impl(std::make_unique<Impl>()) {}
    PhysicsWorld::~PhysicsWorld() { Shutdown(); }

    bool PhysicsWorld::Initialize(const PhysicsConfig& config) { return m_impl->Initialize(config); }
    void PhysicsWorld::Shutdown() { m_impl->Shutdown(); }
    bool PhysicsWorld::Step(float delta_seconds) { return m_impl->Step(delta_seconds); }
    BodyHandle PhysicsWorld::CreateBody(const BodySettings& settings) { return m_impl->CreateBody(settings); }
    bool PhysicsWorld::DestroyBody(BodyHandle body) { return m_impl->DestroyBody(body); }
    std::optional<BodyState> PhysicsWorld::GetBodyState(BodyHandle body) const { return m_impl->GetBodyState(body); }
    bool PhysicsWorld::SetPositionAndRotation(
        BodyHandle body,
        const glm::vec3& position,
        const glm::quat& rotation)
    {
        return m_impl->SetPositionAndRotation(body, position, rotation);
    }
    bool PhysicsWorld::SetLinearVelocity(BodyHandle body, const glm::vec3& velocity)
    {
        return m_impl->SetLinearVelocity(body, velocity);
    }
    bool PhysicsWorld::AddImpulse(BodyHandle body, const glm::vec3& impulse)
    {
        return m_impl->AddImpulse(body, impulse);
    }
    bool PhysicsWorld::IsInitialized() const { return m_impl && m_impl->system != nullptr; }
    const std::string& PhysicsWorld::GetLastError() const { return m_impl->error; }

} // namespace Stratium::Physics
