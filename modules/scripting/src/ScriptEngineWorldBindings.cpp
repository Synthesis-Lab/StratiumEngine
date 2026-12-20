#include "ScriptEngineWorldBindings.hpp"

#include "StratiumEngine/Graphics/SceneComponents.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <limits>
#include <string>
#include <tuple>

namespace Stratium::Scripting::Detail {
    namespace {

        bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z);
        }

    } // namespace

    sol::table CreateEntityModule(
        sol::state& lua, World* world,
        std::function<bool(ECS::Entity)> destroy_entity)
    {
        auto module = lua.create_table();
        module.set_function("create", [world](const std::string& name) {
            return world->CreateEntity(name);
        });
        module.set_function("destroy", [destroy_entity](ECS::Entity entity) {
            return destroy_entity(entity);
        });
        module.set_function("is_alive", [world](ECS::Entity entity) {
            return world->IsAlive(entity);
        });
        return module;
    }

    sol::table CreateSceneModule(sol::state& lua, World* world)
    {
        auto module = lua.create_table();
        module.set_function(
            "set_mode", [world](const std::string& mode) {
                if (mode != "2d" && mode != "3d") {
                    return std::tuple{
                        false, std::string{"Scene mode must be '2d' or '3d'."}};
                }
                if (world->GetRegistry().IsIterating() ||
                    !world->GetRegistry().GetAliveEntities().empty()) {
                    return std::tuple{
                        false,
                        std::string{
                            "Scene mode can only change before entities are created."}};
                }
                world->set_scene_type(mode == "3d"
                    ? World::scene_type::three_dimensional
                    : World::scene_type::two_dimensional);
                return std::tuple{true, std::string{}};
            });
        module.set_function("is_2d", [world] {
            return world->get_scene_type() ==
                   World::scene_type::two_dimensional;
        });
        module.set_function("is_3d", [world] {
            return world->get_scene_type() ==
                   World::scene_type::three_dimensional;
        });
        module.set_function(
            "add_camera", [world](ECS::Entity entity, bool primary) {
                if (!world->IsAlive(entity) ||
                    world->GetRegistry().Has<Graphics::camera_component>(
                        entity)) {
                    return false;
                }
                world->GetRegistry().Emplace<Graphics::camera_component>(
                    entity, Graphics::camera_component{.primary = primary});
                return true;
            });
        module.set_function(
            "get_camera", [&lua, world](ECS::Entity entity) -> sol::object {
                const auto* camera = world->GetRegistry().TryGet<
                    Graphics::camera_component>(entity);
                if (!camera) {
                    return sol::make_object(lua, sol::nil);
                }
                auto result = lua.create_table();
                result["primary"] = camera->primary;
                result["orthographic_height"] = camera->orthographic_height;
                result["vertical_fov_radians"] = camera->vertical_fov_radians;
                result["near_plane"] = camera->near_plane;
                result["far_plane"] = camera->far_plane;
                return result;
            });
        module.set_function(
            "set_camera",
            [world](ECS::Entity entity, bool primary,
                float orthographic_height, float vertical_fov_radians,
                float near_plane, float far_plane) {
                auto* camera = world->GetRegistry().TryGet<
                    Graphics::camera_component>(entity);
                if (!camera || !std::isfinite(orthographic_height) ||
                    orthographic_height <= 0.0f ||
                    !std::isfinite(vertical_fov_radians) ||
                    vertical_fov_radians <= 0.0f ||
                    vertical_fov_radians >= 3.14159265358979323846f ||
                    !std::isfinite(near_plane) ||
                    !std::isfinite(far_plane) || near_plane <= 0.0f ||
                    far_plane <= near_plane) {
                    return false;
                }
                camera->primary = primary;
                camera->orthographic_height = orthographic_height;
                camera->vertical_fov_radians = vertical_fov_radians;
                camera->near_plane = near_plane;
                camera->far_plane = far_plane;
                return true;
            });
        module.set_function("remove_camera", [world](ECS::Entity entity) {
            return world->GetRegistry().Remove<Graphics::camera_component>(
                entity);
        });
        module.set_function(
            "add_light", [world](ECS::Entity entity, const std::string& type,
                              const glm::vec3& color, float intensity) {
                if (!world->IsAlive(entity) ||
                    world->GetRegistry().Has<Graphics::light_component>(
                        entity) ||
                    (type != "directional" && type != "point") ||
                    !IsFinite(color) || !std::isfinite(intensity) ||
                    color.x < 0.0f || color.y < 0.0f || color.z < 0.0f ||
                    intensity < 0.0f) {
                    return false;
                }
                Graphics::light_component light;
                light.type = type == "point"
                    ? Graphics::light_type::point
                    : Graphics::light_type::directional;
                light.color = color;
                light.intensity = intensity;
                world->GetRegistry().Emplace<Graphics::light_component>(
                    entity, light);
                return true;
            });
        module.set_function(
            "get_light", [&lua, world](ECS::Entity entity) -> sol::object {
                const auto* light = world->GetRegistry().TryGet<
                    Graphics::light_component>(entity);
                if (!light) {
                    return sol::make_object(lua, sol::nil);
                }
                auto result = lua.create_table();
                result["type"] = light->type == Graphics::light_type::point
                    ? "point"
                    : "directional";
                result["color"] = light->color;
                result["intensity"] = light->intensity;
                result["enabled"] = light->enabled;
                return result;
            });
        module.set_function(
            "set_light", [world](ECS::Entity entity, const std::string& type,
                              const glm::vec3& color, float intensity,
                              bool enabled) {
                auto* light = world->GetRegistry().TryGet<
                    Graphics::light_component>(entity);
                if (!light || (type != "directional" && type != "point") ||
                    !IsFinite(color) || !std::isfinite(intensity) ||
                    color.x < 0.0f || color.y < 0.0f || color.z < 0.0f ||
                    intensity < 0.0f) {
                    return false;
                }
                light->type = type == "point"
                    ? Graphics::light_type::point
                    : Graphics::light_type::directional;
                light->color = color;
                light->intensity = intensity;
                light->enabled = enabled;
                return true;
            });
        module.set_function("remove_light", [world](ECS::Entity entity) {
            return world->GetRegistry().Remove<Graphics::light_component>(
                entity);
        });
        return module;
    }

    sol::table CreateCoreModule(
        sol::state& lua, World* world, const bool* scripts_running)
    {
        auto module = lua.create_table();
        module.set_function("is_playing", [scripts_running] {
            return *scripts_running;
        });
        module.set_function("entity_count", [world] {
            return world->EntityCount();
        });
        return module;
    }

    sol::table CreateECSModule(sol::state& lua, World* world)
    {
        auto module = lua.create_table();
        module.set_function("entity_count", [world] {
            return world->EntityCount();
        });
        module.set_function("get_name", [&lua, world](ECS::Entity entity) {
            if (!world->IsAlive(entity)) {
                return sol::make_object(lua, sol::nil);
            }
            return sol::make_object(
                lua, std::string{world->GetEntityName(entity)});
        });
        module.set_function(
            "set_name", [world](ECS::Entity entity, const std::string& name) {
                return world->SetEntityName(entity, name);
            });
        module.set_function(
            "find_by_name", [&lua, world](const std::string& name) -> sol::object {
                sol::object found = sol::make_object(lua, sol::nil);
                for (const auto entity :
                     world->GetRegistry().GetAliveEntities()) {
                    if (world->GetEntityName(entity) == name) {
                        found = sol::make_object(lua, entity);
                        break;
                    }
                }
                return found;
            });
        module.set_function("has_transform", [world](ECS::Entity entity) {
            return world->IsAlive(entity) &&
                   world->TryGetTransform(entity) != nullptr;
        });
        module.set_function(
            "get_parent", [&lua, world](ECS::Entity entity) -> sol::object {
                if (!world->IsAlive(entity)) {
                    return sol::make_object(lua, sol::nil);
                }
                const auto* transform = world->TryGetTransform(entity);
                return transform && transform->GetParent()
                    ? sol::make_object(lua, transform->GetParent())
                    : sol::make_object(lua, sol::nil);
            });
        module.set_function(
            "set_parent", [world](ECS::Entity child, ECS::Entity parent) {
                return world->SetParent(child, parent);
            });
        module.set_function("clear_parent", [world](ECS::Entity child) {
            return world->SetParent(child, {});
        });
        return module;
    }

    sol::table CreateTransformModule(sol::state& lua, World* world)
    {
        auto module = lua.create_table();
        module.set_function(
            "get_position", [&lua, world](ECS::Entity entity) -> sol::object {
                if (!world->IsAlive(entity)) {
                    return sol::make_object(lua, sol::nil);
                }
                const auto* transform = world->TryGetTransform(entity);
                return transform
                    ? sol::make_object(lua, transform->GetLocalPosition())
                    : sol::make_object(lua, sol::nil);
            });
        module.set_function(
            "set_position", [world](ECS::Entity entity,
                                     const glm::vec3& position) {
                if (!world->IsAlive(entity) || !std::isfinite(position.x) ||
                    !std::isfinite(position.y) || !std::isfinite(position.z)) {
                    return false;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalPosition(position);
                return true;
            });
        module.set_function(
            "translate", [world](ECS::Entity entity,
                                 const glm::vec3& offset) {
                if (!world->IsAlive(entity) || !IsFinite(offset)) {
                    return false;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalPosition(
                    transform->GetLocalPosition() + offset);
                return true;
            });
        module.set_function(
            "get_scale", [&lua, world](ECS::Entity entity) -> sol::object {
                const auto* transform = world->TryGetTransform(entity);
                return transform
                    ? sol::make_object(lua, transform->GetLocalScale())
                    : sol::make_object(lua, sol::nil);
            });
        module.set_function(
            "set_scale", [world](ECS::Entity entity,
                                  const glm::vec3& scale) {
                if (!world->IsAlive(entity) || !IsFinite(scale) ||
                    scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f) {
                    return false;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalScale(scale);
                return true;
            });
        module.set_function(
            "get_rotation", [&lua, world](ECS::Entity entity) -> sol::object {
                const auto* transform = world->TryGetTransform(entity);
                return transform
                    ? sol::make_object(lua, transform->GetLocalRotation())
                    : sol::make_object(lua, sol::nil);
            });
        module.set_function(
            "set_rotation", [world](ECS::Entity entity,
                                     const glm::quat& rotation) {
                if (!world->IsAlive(entity) || !std::isfinite(rotation.w) ||
                    !std::isfinite(rotation.x) ||
                    !std::isfinite(rotation.y) ||
                    !std::isfinite(rotation.z)) {
                    return false;
                }
                const float length_squared =
                    rotation.w * rotation.w + rotation.x * rotation.x +
                    rotation.y * rotation.y + rotation.z * rotation.z;
                if (!std::isfinite(length_squared) ||
                    length_squared <= std::numeric_limits<float>::epsilon()) {
                    return false;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalRotation(glm::normalize(rotation));
                return true;
            });
        module.set_function(
            "rotate", [world](ECS::Entity entity,
                               const glm::quat& rotation) {
                if (!world->IsAlive(entity) || !std::isfinite(rotation.w) ||
                    !std::isfinite(rotation.x) ||
                    !std::isfinite(rotation.y) ||
                    !std::isfinite(rotation.z)) {
                    return false;
                }
                const float length_squared =
                    rotation.w * rotation.w + rotation.x * rotation.x +
                    rotation.y * rotation.y + rotation.z * rotation.z;
                if (!std::isfinite(length_squared) ||
                    length_squared <= std::numeric_limits<float>::epsilon()) {
                    return false;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                const auto result =
                    transform->GetLocalRotation() * glm::normalize(rotation);
                transform->SetLocalRotation(glm::normalize(result));
                return true;
            });
        return module;
    }

} // namespace Stratium::Scripting::Detail