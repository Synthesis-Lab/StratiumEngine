#include "ScriptEngineWorldBindings.hpp"

#include "StratiumEngine/Graphics/SceneComponents.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <limits>
#include <string>

namespace Stratium::Scripting::Detail {
    namespace {

        bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z);
        }

    } // namespace

    void PushEntityModule(lua_State* lua, World* world)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);
        SetTableFunction(lua, module_index, "create", [world](lua_State* state) {
            PushEntity(state, world->CreateEntity(CheckString(state, 1)));
            return 1;
        });
        SetTableFunction(
            lua, module_index, "is_alive", [world](lua_State* state) {
                lua_pushboolean(
                    state, world->IsAlive(CheckEntity(state, 1)) ? 1 : 0);
                return 1;
            });
    }

    void PushSceneModule(lua_State* lua, World* world)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);
        SetTableFunction(
            lua, module_index, "set_mode", [world](lua_State* state) {
                const std::string mode = CheckString(state, 1);
                if (mode != "2d" && mode != "3d") {
                    return PushBoolErrorTuple(
                        state, false, "Scene mode must be '2d' or '3d'.");
                }
                if (world->GetRegistry().IsIterating() ||
                    !world->GetRegistry().GetAliveEntities().empty()) {
                    return PushBoolErrorTuple(
                        state, false,
                        "Scene mode can only change before entities are created.");
                }
                world->set_scene_type(mode == "3d"
                    ? World::scene_type::three_dimensional
                    : World::scene_type::two_dimensional);
                return PushBoolErrorTuple(state, true, {});
            });
        SetTableFunction(lua, module_index, "is_2d", [world](lua_State* state) {
            lua_pushboolean(
                state,
                world->get_scene_type() == World::scene_type::two_dimensional
                    ? 1
                    : 0);
            return 1;
        });
        SetTableFunction(lua, module_index, "is_3d", [world](lua_State* state) {
            lua_pushboolean(
                state,
                world->get_scene_type() == World::scene_type::three_dimensional
                    ? 1
                    : 0);
            return 1;
        });
        SetTableFunction(
            lua, module_index, "add_camera", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const bool primary = CheckBool(state, 2);
                if (!world->IsAlive(entity) ||
                    world->GetRegistry().Has<Graphics::camera_component>(
                        entity)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                world->GetRegistry().Emplace<Graphics::camera_component>(
                    entity, Graphics::camera_component{.primary = primary});
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "get_camera", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto* camera = world->GetRegistry().TryGet<
                    Graphics::camera_component>(entity);
                if (!camera) {
                    lua_pushnil(state);
                    return 1;
                }
                lua_newtable(state);
                const int result_index = lua_gettop(state);
                SetTableField(state, result_index, "primary", camera->primary);
                SetTableField(
                    state, result_index, "orthographic_height",
                    camera->orthographic_height);
                SetTableField(
                    state, result_index, "vertical_fov_radians",
                    camera->vertical_fov_radians);
                SetTableField(
                    state, result_index, "near_plane", camera->near_plane);
                SetTableField(
                    state, result_index, "far_plane", camera->far_plane);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_camera", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const bool primary = CheckBool(state, 2);
                const float orthographic_height = CheckFloat(state, 3);
                const float vertical_fov_radians = CheckFloat(state, 4);
                const float near_plane = CheckFloat(state, 5);
                const float far_plane = CheckFloat(state, 6);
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
                    lua_pushboolean(state, 0);
                    return 1;
                }
                camera->primary = primary;
                camera->orthographic_height = orthographic_height;
                camera->vertical_fov_radians = vertical_fov_radians;
                camera->near_plane = near_plane;
                camera->far_plane = far_plane;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "remove_camera", [world](lua_State* state) {
                lua_pushboolean(
                    state,
                    world->GetRegistry().Remove<Graphics::camera_component>(
                        CheckEntity(state, 1))
                        ? 1
                        : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "add_light", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const std::string type = CheckString(state, 2);
                const auto color = CheckVec3(state, 3);
                const float intensity = CheckFloat(state, 4);
                if (!world->IsAlive(entity) ||
                    world->GetRegistry().Has<Graphics::light_component>(
                        entity) ||
                    (type != "directional" && type != "point") ||
                    !IsFinite(color) || !std::isfinite(intensity) ||
                    color.x < 0.0f || color.y < 0.0f || color.z < 0.0f ||
                    intensity < 0.0f) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                Graphics::light_component light;
                light.type = type == "point"
                    ? Graphics::light_type::point
                    : Graphics::light_type::directional;
                light.color = color;
                light.intensity = intensity;
                world->GetRegistry().Emplace<Graphics::light_component>(
                    entity, light);
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "get_light", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto* light = world->GetRegistry().TryGet<
                    Graphics::light_component>(entity);
                if (!light) {
                    lua_pushnil(state);
                    return 1;
                }
                lua_newtable(state);
                const int result_index = lua_gettop(state);
                SetTableField(
                    state, result_index, "type",
                    light->type == Graphics::light_type::point
                        ? "point"
                        : "directional");
                SetTableField(state, result_index, "color", light->color);
                SetTableField(
                    state, result_index, "intensity", light->intensity);
                SetTableField(state, result_index, "enabled", light->enabled);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_light", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const std::string type = CheckString(state, 2);
                const auto color = CheckVec3(state, 3);
                const float intensity = CheckFloat(state, 4);
                const bool enabled = CheckBool(state, 5);
                auto* light = world->GetRegistry().TryGet<
                    Graphics::light_component>(entity);
                if (!light || (type != "directional" && type != "point") ||
                    !IsFinite(color) || !std::isfinite(intensity) ||
                    color.x < 0.0f || color.y < 0.0f || color.z < 0.0f ||
                    intensity < 0.0f) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                light->type = type == "point"
                    ? Graphics::light_type::point
                    : Graphics::light_type::directional;
                light->color = color;
                light->intensity = intensity;
                light->enabled = enabled;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "remove_light", [world](lua_State* state) {
                lua_pushboolean(
                    state,
                    world->GetRegistry().Remove<Graphics::light_component>(
                        CheckEntity(state, 1))
                        ? 1
                        : 0);
                return 1;
            });
    }

    void PushCoreModule(
        lua_State* lua, World* world, const bool* scripts_running)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);
        SetTableFunction(
            lua, module_index, "is_playing", [scripts_running](lua_State* state) {
                lua_pushboolean(state, *scripts_running ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "entity_count", [world](lua_State* state) {
                lua_pushnumber(
                    state, static_cast<lua_Number>(world->EntityCount()));
                return 1;
            });
    }

    void PushECSModule(lua_State* lua, World* world)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);
        SetTableFunction(
            lua, module_index, "entity_count", [world](lua_State* state) {
                lua_pushnumber(
                    state, static_cast<lua_Number>(world->EntityCount()));
                return 1;
            });
        SetTableFunction(
            lua, module_index, "get_name", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                if (!world->IsAlive(entity)) {
                    lua_pushnil(state);
                    return 1;
                }
                PushValue(state, world->GetEntityName(entity));
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_name", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const std::string name = CheckString(state, 2);
                lua_pushboolean(state, world->SetEntityName(entity, name) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "find_by_name", [world](lua_State* state) {
                const std::string name = CheckString(state, 1);
                for (const auto entity :
                     world->GetRegistry().GetAliveEntities()) {
                    if (world->GetEntityName(entity) == name) {
                        PushEntity(state, entity);
                        return 1;
                    }
                }
                lua_pushnil(state);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "has_transform", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                lua_pushboolean(
                    state,
                    (world->IsAlive(entity) &&
                     world->TryGetTransform(entity) != nullptr)
                        ? 1
                        : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "get_parent", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                if (!world->IsAlive(entity)) {
                    lua_pushnil(state);
                    return 1;
                }
                const auto* transform = world->TryGetTransform(entity);
                if (transform && transform->GetParent()) {
                    PushEntity(state, transform->GetParent());
                    return 1;
                }
                lua_pushnil(state);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_parent", [world](lua_State* state) {
                const auto child = CheckEntity(state, 1);
                const auto parent = CheckEntity(state, 2);
                lua_pushboolean(state, world->SetParent(child, parent) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "clear_parent", [world](lua_State* state) {
                const auto child = CheckEntity(state, 1);
                lua_pushboolean(state, world->SetParent(child, {}) ? 1 : 0);
                return 1;
            });
    }

    void PushTransformModule(lua_State* lua, World* world)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);
        SetTableFunction(
            lua, module_index, "get_position", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                if (!world->IsAlive(entity)) {
                    lua_pushnil(state);
                    return 1;
                }
                const auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    lua_pushnil(state);
                    return 1;
                }
                PushVec3(state, transform->GetLocalPosition());
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_position", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto position = CheckVec3(state, 2);
                if (!world->IsAlive(entity) || !IsFinite(position)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalPosition(position);
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "translate", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto offset = CheckVec3(state, 2);
                if (!world->IsAlive(entity) || !IsFinite(offset)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalPosition(
                    transform->GetLocalPosition() + offset);
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "get_scale", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    lua_pushnil(state);
                    return 1;
                }
                PushVec3(state, transform->GetLocalScale());
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_scale", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto scale = CheckVec3(state, 2);
                if (!world->IsAlive(entity) || !IsFinite(scale) ||
                    scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalScale(scale);
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "get_rotation", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    lua_pushnil(state);
                    return 1;
                }
                PushQuat(state, transform->GetLocalRotation());
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_rotation", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto rotation = CheckQuat(state, 2);
                if (!world->IsAlive(entity) || !std::isfinite(rotation.w) ||
                    !std::isfinite(rotation.x) ||
                    !std::isfinite(rotation.y) ||
                    !std::isfinite(rotation.z)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                const float length_squared =
                    rotation.w * rotation.w + rotation.x * rotation.x +
                    rotation.y * rotation.y + rotation.z * rotation.z;
                if (!std::isfinite(length_squared) ||
                    length_squared <= std::numeric_limits<float>::epsilon()) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                transform->SetLocalRotation(glm::normalize(rotation));
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "rotate", [world](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto rotation = CheckQuat(state, 2);
                if (!world->IsAlive(entity) || !std::isfinite(rotation.w) ||
                    !std::isfinite(rotation.x) ||
                    !std::isfinite(rotation.y) ||
                    !std::isfinite(rotation.z)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                const float length_squared =
                    rotation.w * rotation.w + rotation.x * rotation.x +
                    rotation.y * rotation.y + rotation.z * rotation.z;
                if (!std::isfinite(length_squared) ||
                    length_squared <= std::numeric_limits<float>::epsilon()) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto* transform = world->TryGetTransform(entity);
                if (!transform) {
                    transform = &world->AddTransform(entity);
                }
                const auto result =
                    transform->GetLocalRotation() * glm::normalize(rotation);
                transform->SetLocalRotation(glm::normalize(result));
                lua_pushboolean(state, 1);
                return 1;
            });
    }

} // namespace Stratium::Scripting::Detail