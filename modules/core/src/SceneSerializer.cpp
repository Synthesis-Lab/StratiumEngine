#include "StratiumEngine/Core/SceneSerializer.hpp"

#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Stratium {
    namespace {

        constexpr std::size_t MaximumSceneEntities = 1'000'000;
        constexpr std::uintmax_t MaximumSceneFileBytes = 64 * 1024 * 1024;
        constexpr std::int64_t NoParent = -1;

        struct SerializedEntity {
            std::string name;
            glm::vec3 position{0.0f};
            glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
            glm::vec3 scale{1.0f};
            std::int64_t parent = NoParent;
            std::string mesh_3d_asset_id;
            bool mesh_3d_visible = true;
            std::string mesh_2d_asset_id;
            std::int32_t mesh_2d_layer = 0;
            bool mesh_2d_visible = true;
            std::string texture_2d_asset_id;
            glm::vec4 sprite_tint{1.0f};
            bool has_rigid_body = false;
            Physics::BodySettings rigid_body;
            bool has_rigid_body_2d = false;
            Physics::Body2DSettings rigid_body_2d;
        };

        bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z);
        }

        bool IsFinite(const glm::vec2& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y);
        }

        bool IsValid(const Physics::BodySettings& settings)
        {
            if (settings.shape != Physics::ShapeType::Box &&
                settings.shape != Physics::ShapeType::Sphere) {
                return false;
            }
            if (settings.motion != Physics::BodyMotion::Static &&
                settings.motion != Physics::BodyMotion::Kinematic &&
                settings.motion != Physics::BodyMotion::Dynamic) {
                return false;
            }
            if (!std::isfinite(settings.friction) || settings.friction < 0.0f ||
                !std::isfinite(settings.restitution) ||
                settings.restitution < 0.0f || settings.restitution > 1.0f ||
                !std::isfinite(settings.radius) ||
                !std::isfinite(settings.mass) ||
                !IsFinite(settings.half_extents) ||
                (settings.motion == Physics::BodyMotion::Dynamic &&
                 (!std::isfinite(settings.mass) || settings.mass <= 0.0f))) {
                return false;
            }
            return settings.shape == Physics::ShapeType::Box
                ? IsFinite(settings.half_extents) &&
                      settings.half_extents.x > 0.0f &&
                      settings.half_extents.y > 0.0f &&
                      settings.half_extents.z > 0.0f
                : std::isfinite(settings.radius) && settings.radius > 0.0f;
        }

        bool IsValid(const Physics::Body2DSettings& settings)
        {
            if (settings.shape != Physics::Shape2DType::Box &&
                settings.shape != Physics::Shape2DType::Circle) {
                return false;
            }
            if (settings.motion != Physics::Body2DMotion::Static &&
                settings.motion != Physics::Body2DMotion::Kinematic &&
                settings.motion != Physics::Body2DMotion::Dynamic) {
                return false;
            }
            if (!std::isfinite(settings.density) || settings.density < 0.0f ||
                !std::isfinite(settings.friction) || settings.friction < 0.0f ||
                !std::isfinite(settings.restitution) ||
                settings.restitution < 0.0f || settings.restitution > 1.0f ||
                !std::isfinite(settings.gravity_scale) ||
                settings.gravity_scale < 0.0f ||
                !std::isfinite(settings.radius) ||
                !IsFinite(settings.half_extents) ||
                (settings.motion == Physics::Body2DMotion::Dynamic &&
                 settings.density <= 0.0f)) {
                return false;
            }
            return settings.shape == Physics::Shape2DType::Box
                ? IsFinite(settings.half_extents) &&
                      settings.half_extents.x > 0.0f &&
                      settings.half_extents.y > 0.0f
                : std::isfinite(settings.radius) && settings.radius > 0.0f;
        }

    } // namespace

    bool SceneSerializer::Serialize(
        const World& world,
        std::string& output,
        std::string& error)
    {
        output.clear();
        if (world.GetRegistry().IsIterating()) {
            error = "Scene serialization is not allowed during ECS iteration.";
            return false;
        }
        if (world.EntityCount() > MaximumSceneEntities) {
            error = "Scene exceeds the supported entity limit.";
            return false;
        }

        const auto entities = world.GetRegistry().GetAliveEntities();
        const auto& registry = world.GetRegistry();
        const std::size_t known_active_pool_count =
            static_cast<std::size_t>(registry.ComponentPoolSize<EntityName>() != 0) +
            static_cast<std::size_t>(registry.ComponentPoolSize<Transform>() != 0) +
            static_cast<std::size_t>(registry.ComponentPoolSize<RigidBody>() != 0) +
            static_cast<std::size_t>(registry.ComponentPoolSize<RigidBody2D>() != 0) +
            static_cast<std::size_t>(
                registry.ComponentPoolSize<Graphics::MeshRender>() != 0) +
            static_cast<std::size_t>(
                registry.ComponentPoolSize<Graphics::MeshRender2D>() != 0);
        if (registry.ActiveComponentPoolCount() > known_active_pool_count) {
            error = "Scene version 4 cannot serialize custom ECS component types.";
            return false;
        }
        std::unordered_map<std::uint32_t, std::uint32_t> scene_ids;
        scene_ids.reserve(entities.size());
        for (std::uint32_t index = 0; index < entities.size(); ++index) {
            scene_ids.emplace(entities[index].index, index);
        }

        std::vector<SerializedEntity> records;
        records.reserve(entities.size());
        for (const auto entity : entities) {
            const auto* transform = world.TryGetTransform(entity);
            if (!transform) {
                error = "Scene version 4 requires every entity to have a Transform.";
                return false;
            }
            SerializedEntity record;
            record.name = std::string{world.GetEntityName(entity)};
            if (record.name.empty()) {
                record.name = "Entity " + std::to_string(entity.index);
            }
            record.position = transform->GetLocalPosition();
            record.rotation = transform->GetLocalRotation();
            record.scale = transform->GetLocalScale();
            if (const auto* mesh = registry.TryGet<Graphics::MeshRender>(entity)) {
                if (mesh->asset_id.empty()) {
                    error = "3D MeshRender requires a stable asset ID for scene serialization.";
                    return false;
                }
                record.mesh_3d_asset_id = mesh->asset_id;
                record.mesh_3d_visible = mesh->visible;
            }
            if (const auto* mesh_2d =
                    registry.TryGet<Graphics::MeshRender2D>(entity)) {
                if (mesh_2d->asset_id.empty()) {
                    error = "2D MeshRender2D requires a stable asset ID for scene serialization.";
                    return false;
                }
                record.mesh_2d_asset_id = mesh_2d->asset_id;
                record.mesh_2d_layer = mesh_2d->layer;
                record.mesh_2d_visible = mesh_2d->visible;
                record.texture_2d_asset_id = mesh_2d->texture_asset_id;
                record.sprite_tint = mesh_2d->tint;
            }
            if (const auto* rigid_body = registry.TryGet<RigidBody>(entity)) {
                record.has_rigid_body = true;
                record.rigid_body = rigid_body->GetSettings();
                if (!IsValid(record.rigid_body)) {
                    error = "Scene contains invalid 3D Physics body settings.";
                    return false;
                }
            }
            if (const auto* rigid_body_2d = registry.TryGet<RigidBody2D>(entity)) {
                record.has_rigid_body_2d = true;
                record.rigid_body_2d = rigid_body_2d->GetSettings();
                if (!IsValid(record.rigid_body_2d)) {
                    error = "Scene contains invalid 2D Physics body settings.";
                    return false;
                }
            }
            if (record.has_rigid_body && record.has_rigid_body_2d) {
                error = "An entity cannot have both 2D and 3D Physics bodies.";
                return false;
            }
            const auto parent = transform->GetParent();
            if (parent) {
                const auto found = scene_ids.find(parent.index);
                if (found == scene_ids.end()) {
                    error = "Scene contains a Transform parent outside the World.";
                    return false;
                }
                record.parent = found->second;
            }
            const float rotation_length = glm::dot(record.rotation, record.rotation);
            if (!IsFinite(record.position) || !IsFinite(record.scale) ||
                !std::isfinite(record.rotation.x) ||
                !std::isfinite(record.rotation.y) ||
                !std::isfinite(record.rotation.z) ||
                !std::isfinite(record.rotation.w) ||
                !std::isfinite(rotation_length) ||
                rotation_length <= std::numeric_limits<float>::epsilon()) {
                error = "Scene contains a non-finite Transform or invalid rotation.";
                return false;
            }
            if (!std::isfinite(record.sprite_tint.r) ||
                !std::isfinite(record.sprite_tint.g) ||
                !std::isfinite(record.sprite_tint.b) ||
                !std::isfinite(record.sprite_tint.a)) {
                error = "Scene contains a non-finite 2D sprite tint.";
                return false;
            }
            records.push_back(std::move(record));
        }

        std::ostringstream stream;
        stream.imbue(std::locale::classic());
        stream << "STRATIUM_SCENE " << CurrentVersion << '\n'
               << "entities " << records.size() << '\n'
               << std::setprecision(std::numeric_limits<float>::max_digits10);
        for (std::size_t id = 0; id < records.size(); ++id) {
            const auto& record = records[id];
            stream << "entity " << id << ' ' << std::quoted(record.name) << ' '
                   << record.position.x << ' ' << record.position.y << ' '
                   << record.position.z << ' '
                   << record.rotation.x << ' ' << record.rotation.y << ' '
                   << record.rotation.z << ' ' << record.rotation.w << ' '
                   << record.scale.x << ' ' << record.scale.y << ' '
                   << record.scale.z << ' ' << record.parent << ' '
                   << std::quoted(record.mesh_3d_asset_id) << ' '
                   << record.mesh_3d_visible << ' '
                   << std::quoted(record.mesh_2d_asset_id) << ' '
                   << record.mesh_2d_layer << ' ' << record.mesh_2d_visible << ' '
                   << std::quoted(record.texture_2d_asset_id) << ' '
                   << record.sprite_tint.r << ' ' << record.sprite_tint.g << ' '
                   << record.sprite_tint.b << ' ' << record.sprite_tint.a << ' '
                   << record.has_rigid_body;
            if (record.has_rigid_body) {
                const auto& body = record.rigid_body;
                stream << ' ' << static_cast<unsigned int>(body.shape)
                       << ' ' << static_cast<unsigned int>(body.motion)
                       << ' ' << body.half_extents.x << ' '
                       << body.half_extents.y << ' ' << body.half_extents.z
                       << ' ' << body.radius << ' ' << body.mass << ' '
                       << body.friction << ' ' << body.restitution;
            }
            stream << ' ' << record.has_rigid_body_2d;
            if (record.has_rigid_body_2d) {
                const auto& body = record.rigid_body_2d;
                stream << ' ' << static_cast<unsigned int>(body.shape)
                       << ' ' << static_cast<unsigned int>(body.motion)
                       << ' ' << body.half_extents.x << ' '
                       << body.half_extents.y << ' ' << body.radius << ' '
                       << body.density << ' ' << body.friction << ' '
                       << body.restitution << ' ' << body.gravity_scale << ' '
                       << body.fixed_rotation;
            }
            stream << '\n';
        }
        if (!stream) {
            error = "Failed to serialize scene data.";
            return false;
        }
        output = stream.str();
        if (output.size() > MaximumSceneFileBytes) {
            error = "Serialized scene exceeds the supported file size.";
            return false;
        }
        error.clear();
        return true;
    }

    bool SceneSerializer::Deserialize(
        World& world,
        std::string_view input,
        std::string& error)
    {
        if (input.size() > MaximumSceneFileBytes) {
            error = "Scene data exceeds the supported file size.";
            return false;
        }
        if (world.GetRegistry().IsIterating()) {
            error = "Scene deserialization is not allowed during ECS iteration.";
            return false;
        }
        std::istringstream stream{std::string{input}};
        stream.imbue(std::locale::classic());
        std::string magic;
        unsigned int version = 0;
        std::string entities_label;
        std::size_t entity_count = 0;
        if (!(stream >> magic >> version) || magic != "STRATIUM_SCENE") {
            error = "Scene header is missing or invalid.";
            return false;
        }
        if (version != 1 && version != 2 && version != 3 &&
            version != CurrentVersion) {
            error = "Unsupported scene format version: " + std::to_string(version);
            return false;
        }
        if (!(stream >> entities_label >> entity_count) || entities_label != "entities" ||
            entity_count > MaximumSceneEntities) {
            error = "Scene entity count is missing, invalid, or exceeds the supported limit.";
            return false;
        }

        std::vector<SerializedEntity> records(entity_count);
        std::vector<bool> ids_seen(entity_count, false);
        for (std::size_t row = 0; row < entity_count; ++row) {
            std::string label;
            std::size_t id = 0;
            SerializedEntity record;
            if (!(stream >> label >> id >> std::quoted(record.name) >>
                    record.position.x >> record.position.y >> record.position.z >>
                    record.rotation.x >> record.rotation.y >>
                    record.rotation.z >> record.rotation.w >>
                    record.scale.x >> record.scale.y >> record.scale.z >>
                    record.parent) ||
                label != "entity" || id >= entity_count || ids_seen[id]) {
                error = "Scene contains a malformed or duplicate entity record.";
                return false;
            }
            if (version >= 2 &&
                !(stream >> std::quoted(record.mesh_3d_asset_id) >>
                    record.mesh_3d_visible >>
                    std::quoted(record.mesh_2d_asset_id) >>
                    record.mesh_2d_layer >> record.mesh_2d_visible)) {
                error = "Scene contains malformed renderable asset references.";
                return false;
            }
            if (version >= 3 &&
                !(stream >> std::quoted(record.texture_2d_asset_id) >>
                    record.sprite_tint.r >> record.sprite_tint.g >>
                    record.sprite_tint.b >> record.sprite_tint.a)) {
                error = "Scene contains malformed 2D sprite settings.";
                return false;
            }
            if (version >= 4) {
                unsigned int shape = 0;
                unsigned int motion = 0;
                if (!(stream >> record.has_rigid_body)) {
                    error = "Scene contains malformed 3D Physics component data.";
                    return false;
                }
                if (record.has_rigid_body) {
                    auto& body = record.rigid_body;
                    if (!(stream >> shape >> motion >>
                            body.half_extents.x >> body.half_extents.y >>
                            body.half_extents.z >> body.radius >> body.mass >>
                            body.friction >> body.restitution)) {
                        error = "Scene contains malformed 3D Physics body settings.";
                        return false;
                    }
                    if (shape > static_cast<unsigned int>(Physics::ShapeType::Sphere) ||
                        motion > static_cast<unsigned int>(Physics::BodyMotion::Dynamic)) {
                        error = "Scene contains unsupported 3D Physics enum values.";
                        return false;
                    }
                    body.shape = static_cast<Physics::ShapeType>(shape);
                    body.motion = static_cast<Physics::BodyMotion>(motion);
                    if (!IsValid(body)) {
                        error = "Scene contains invalid 3D Physics body settings.";
                        return false;
                    }
                }
                if (!(stream >> record.has_rigid_body_2d)) {
                    error = "Scene contains malformed 2D Physics component data.";
                    return false;
                }
                if (record.has_rigid_body_2d) {
                    auto& body = record.rigid_body_2d;
                    if (!(stream >> shape >> motion >>
                            body.half_extents.x >> body.half_extents.y >>
                            body.radius >> body.density >> body.friction >>
                            body.restitution >> body.gravity_scale >>
                            body.fixed_rotation)) {
                        error = "Scene contains malformed 2D Physics body settings.";
                        return false;
                    }
                    if (shape > static_cast<unsigned int>(Physics::Shape2DType::Circle) ||
                        motion > static_cast<unsigned int>(Physics::Body2DMotion::Dynamic)) {
                        error = "Scene contains unsupported 2D Physics enum values.";
                        return false;
                    }
                    body.shape = static_cast<Physics::Shape2DType>(shape);
                    body.motion = static_cast<Physics::Body2DMotion>(motion);
                    if (!IsValid(body)) {
                        error = "Scene contains invalid 2D Physics body settings.";
                        return false;
                    }
                }
                if (record.has_rigid_body && record.has_rigid_body_2d) {
                    error = "An entity cannot have both 2D and 3D Physics bodies.";
                    return false;
                }
            }
            ids_seen[id] = true;
            records[id] = std::move(record);
        }
        if (std::find(ids_seen.begin(), ids_seen.end(), false) != ids_seen.end()) {
            error = "Scene entity identifiers are not contiguous.";
            return false;
        }
        stream >> std::ws;
        if (!stream.eof()) {
            error = "Scene contains unexpected trailing data.";
            return false;
        }

        for (const auto& record : records) {
            const float rotation_length = glm::dot(record.rotation, record.rotation);
            if (record.name.empty() || !IsFinite(record.position) ||
                !IsFinite(record.scale) ||
                !std::isfinite(record.sprite_tint.r) ||
                !std::isfinite(record.sprite_tint.g) ||
                !std::isfinite(record.sprite_tint.b) ||
                !std::isfinite(record.sprite_tint.a) ||
                !std::isfinite(record.rotation.x) ||
                !std::isfinite(record.rotation.y) ||
                !std::isfinite(record.rotation.z) ||
                !std::isfinite(record.rotation.w) ||
                !std::isfinite(rotation_length) ||
                rotation_length <= std::numeric_limits<float>::epsilon() ||
                record.parent < NoParent ||
                (record.parent >= 0 &&
                 static_cast<std::uint64_t>(record.parent) >= entity_count)) {
                error = "Scene contains an invalid entity name, Transform, or parent reference.";
                return false;
            }
        }

        std::vector<std::uint8_t> visit_states(entity_count, 0);
        std::vector<std::size_t> ancestry;
        for (std::size_t start = 0; start < entity_count; ++start) {
            if (visit_states[start] != 0) {
                continue;
            }
            ancestry.clear();
            auto current = static_cast<std::int64_t>(start);
            while (current >= 0 && visit_states[static_cast<std::size_t>(current)] == 0) {
                const auto current_index = static_cast<std::size_t>(current);
                visit_states[current_index] = 1;
                ancestry.push_back(current_index);
                current = records[current_index].parent;
            }
            if (current >= 0 && visit_states[static_cast<std::size_t>(current)] == 1) {
                error = "Scene Transform hierarchy contains a cycle.";
                return false;
            }
            for (const auto index : ancestry) {
                visit_states[index] = 2;
            }
        }

        World staging_world;
        staging_world.m_physics = world.m_physics;
        staging_world.m_physics_2d = world.m_physics_2d;
        std::vector<ECS::Entity> loaded_entities;
        loaded_entities.reserve(entity_count);
        try {
            for (const auto& record : records) {
                const auto entity = staging_world.CreateEntity(record.name);
                auto& transform = staging_world.AddTransform(entity);
                transform.SetLocalPosition(record.position);
                transform.SetLocalRotation(glm::normalize(record.rotation));
                transform.SetLocalScale(record.scale);
                if (!record.mesh_3d_asset_id.empty()) {
                    staging_world.GetRegistry().Emplace<Graphics::MeshRender>(
                        entity,
                        Graphics::MeshRender{
                            {}, record.mesh_3d_visible, record.mesh_3d_asset_id});
                }
                if (!record.mesh_2d_asset_id.empty()) {
                    staging_world.GetRegistry().Emplace<Graphics::MeshRender2D>(
                        entity,
                        Graphics::MeshRender2D{
                            {},
                            record.mesh_2d_layer,
                            record.mesh_2d_visible,
                            record.mesh_2d_asset_id,
                            {},
                            record.texture_2d_asset_id,
                            record.sprite_tint});
                }
                if (record.has_rigid_body) {
                    auto& rigid_body =
                        staging_world.GetRegistry().Emplace<RigidBody>(entity);
                    rigid_body.m_settings = record.rigid_body;
                }
                if (record.has_rigid_body_2d) {
                    auto& rigid_body =
                        staging_world.GetRegistry().Emplace<RigidBody2D>(entity);
                    rigid_body.m_settings = record.rigid_body_2d;
                }
                loaded_entities.push_back(entity);
            }
        } catch (const std::exception& exception) {
            error = std::string{"Could not create scene entities: "} + exception.what();
            return false;
        }
        for (std::size_t index = 0; index < records.size(); ++index) {
            const auto parent = records[index].parent;
            if (parent >= 0 &&
                !staging_world.SetParent(loaded_entities[index],
                    loaded_entities[static_cast<std::size_t>(parent)])) {
                error = "Could not restore scene hierarchy: " +
                    staging_world.GetLastError();
                return false;
            }
        }
        if (!staging_world.UpdateTransforms()) {
            error = "Could not update loaded scene transforms: " +
                staging_world.GetLastError();
            return false;
        }
        bool physics_bodies_created = true;
        for (std::size_t index = 0; index < records.size(); ++index) {
            const auto entity = loaded_entities[index];
            if (auto* rigid_body =
                    staging_world.GetRegistry().TryGet<RigidBody>(entity);
                rigid_body && staging_world.m_physics &&
                !staging_world.CreatePhysicsBody(entity, *rigid_body)) {
                error = "Could not restore 3D Physics body: " +
                    staging_world.GetLastError();
                physics_bodies_created = false;
                break;
            }
            if (auto* rigid_body =
                    staging_world.GetRegistry().TryGet<RigidBody2D>(entity);
                rigid_body && staging_world.m_physics_2d &&
                !staging_world.CreatePhysics2DBody(entity, *rigid_body)) {
                error = "Could not restore 2D Physics body: " +
                    staging_world.GetLastError();
                physics_bodies_created = false;
                break;
            }
        }
        if (!physics_bodies_created) {
            return false;
        }
        if (!world.Clear()) {
            error = "Could not replace the current World: " + world.GetLastError();
            return false;
        }
        world.GetRegistry() = std::move(staging_world.GetRegistry());
        staging_world.m_physics = nullptr;
        staging_world.m_physics_2d = nullptr;
        error.clear();
        return true;
    }

    bool SceneSerializer::Save(
        const World& world,
        const std::filesystem::path& path,
        std::string& error)
    {
        if (path.empty()) {
            error = "Scene file path cannot be empty.";
            return false;
        }
        std::string serialized;
        if (!Serialize(world, serialized, error)) {
            return false;
        }
        static std::atomic_uint64_t temporary_sequence{0};
        const auto temporary_id =
            std::chrono::steady_clock::now().time_since_epoch().count() ^
            temporary_sequence.fetch_add(1, std::memory_order_relaxed);
        auto temporary_path = path;
        temporary_path += ".tmp-" + std::to_string(temporary_id);
        std::ofstream file(temporary_path, std::ios::binary | std::ios::trunc);
        if (!file) {
            error = "Could not open temporary scene file for writing: " +
                temporary_path.string();
            return false;
        }
        file.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
        file.flush();
        if (!file) {
            error = "Could not write complete temporary scene file: " +
                temporary_path.string();
            file.close();
            std::error_code cleanup_error;
            std::filesystem::remove(temporary_path, cleanup_error);
            return false;
        }
        file.close();
        if (!file) {
            error = "Could not close temporary scene file: " +
                temporary_path.string();
            std::error_code cleanup_error;
            std::filesystem::remove(temporary_path, cleanup_error);
            return false;
        }

#if defined(_WIN32)
        if (!MoveFileExW(
                temporary_path.c_str(),
                path.c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            error = "Could not replace scene file (Windows error " +
                std::to_string(GetLastError()) + "): " + path.string();
            std::error_code cleanup_error;
            std::filesystem::remove(temporary_path, cleanup_error);
            return false;
        }
#else
        std::error_code replace_error;
        std::filesystem::rename(temporary_path, path, replace_error);
        if (replace_error) {
            error = "Could not replace scene file: " + replace_error.message();
            std::error_code cleanup_error;
            std::filesystem::remove(temporary_path, cleanup_error);
            return false;
        }
#endif
        error.clear();
        return true;
    }

    bool SceneSerializer::Load(
        World& world,
        const std::filesystem::path& path,
        std::string& error)
    {
        if (path.empty()) {
            error = "Scene file path cannot be empty.";
            return false;
        }
        std::error_code file_error;
        const auto file_size = std::filesystem::file_size(path, file_error);
        if (file_error || file_size > MaximumSceneFileBytes) {
            error = "Scene file is inaccessible or exceeds the supported size.";
            return false;
        }
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            error = "Could not open scene file: " + path.string();
            return false;
        }
        std::string contents(static_cast<std::size_t>(file_size), '\0');
        if (!contents.empty()) {
            file.read(contents.data(), static_cast<std::streamsize>(contents.size()));
        }
        if (!file && !file.eof()) {
            error = "Could not read complete scene file: " + path.string();
            return false;
        }
        return Deserialize(world, contents, error);
    }

} // namespace Stratium
