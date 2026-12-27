#include "ScriptEngineGraphicsBindings.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>

namespace Stratium::Scripting::Detail {
    namespace {

        bool IsFinite(const glm::vec4& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) &&
                   std::isfinite(value.z) && std::isfinite(value.w);
        }

        bool IsValidTint(const glm::vec4& tint)
        {
            return IsFinite(tint) &&
                   !glm::any(glm::lessThan(tint, glm::vec4{0.0f})) &&
                   !glm::any(glm::greaterThan(tint, glm::vec4{1.0f}));
        }

        std::uint64_t MakeEntityKey(ECS::Entity entity)
        {
            return (static_cast<std::uint64_t>(entity.generation) << 32) |
                   static_cast<std::uint64_t>(entity.index);
        }

    } // namespace

    void PushGraphicsModule(
        lua_State* lua, GraphicsBindingContext& context)
    {
        auto* bindings = &context;
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);

        SetTableFunction(
            lua, module_index, "is_available", [bindings](lua_State* state) {
                lua_pushboolean(
                    state,
                    (bindings->renderer && bindings->renderer->IsInitialized())
                        ? 1
                        : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "create_quad", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto tint = CheckVec4(state, 2);
                const auto layer = CheckInt32(state, 3);
                if (!IsValidTint(tint) || !bindings->world->IsAlive(entity)) {
                    return PushBoolErrorTuple(
                        state, false, "Entity and tint must be valid.");
                }
                if (bindings->world->get_scene_type() !=
                    World::scene_type::two_dimensional) {
                    return PushBoolErrorTuple(
                        state, false, "Quads can only be created in 2D scenes.");
                }
                Graphics::MeshHandle quad;
                std::string error;
                if (!bindings->ensure_script_quad(quad, error)) {
                    return PushBoolErrorTuple(state, false, error);
                }
                auto& registry = bindings->world->GetRegistry();
                if (registry.Has<Graphics::MeshRender>(entity)) {
                    return PushBoolErrorTuple(
                        state, false,
                        "Entity already has a 3D render component.");
                }
                auto* renderable =
                    registry.TryGet<Graphics::MeshRender2D>(entity);
                if (!renderable) {
                    renderable =
                        &registry.Emplace<Graphics::MeshRender2D>(entity);
                }
                if (!bindings->world->TryGetTransform(entity)) {
                    bindings->world->AddTransform(entity);
                }
                renderable->mesh = quad;
                renderable->layer = layer;
                renderable->visible = true;
                renderable->asset_id = "stratium://primitives/quad-2d";
                renderable->texture = {};
                renderable->texture_asset_id.clear();
                renderable->tint = tint;
                return PushBoolErrorTuple(state, true, {});
            });
        SetTableFunction(
            lua, module_index, "create_sprite", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const std::string asset_id = CheckString(state, 2);
                const auto layer = CheckInt32(state, 3);
                if (!bindings->world->IsAlive(entity)) {
                    return PushBoolErrorTuple(
                        state, false, "Entity is not alive.");
                }
                if (!bindings->assets || !bindings->assets->IsInitialized()) {
                    return PushBoolErrorTuple(
                        state, false, "AssetManager is unavailable.");
                }
                if (!bindings->renderer ||
                    !bindings->renderer->IsInitialized()) {
                    return PushBoolErrorTuple(
                        state, false, "Renderer is unavailable.");
                }
                if (bindings->world->get_scene_type() !=
                    World::scene_type::two_dimensional) {
                    return PushBoolErrorTuple(
                        state, false,
                        "Sprites can only be created in 2D scenes.");
                }
                std::filesystem::path absolute_path;
                std::string relative_path;
                std::string error;
                if (!bindings->resolve_project_asset(
                        asset_id, {".png", ".jpg", ".jpeg", ".ktx2"},
                        128u * 1024u * 1024u, absolute_path, relative_path,
                        error)) {
                    return PushBoolErrorTuple(state, false, error);
                }
                auto& registry = bindings->world->GetRegistry();
                if (registry.Has<Graphics::MeshRender>(entity)) {
                    return PushBoolErrorTuple(
                        state, false,
                        "Entity already has a 3D render component.");
                }
                Graphics::TextureHandle texture;
                if (const auto found =
                        bindings->script_textures->find(relative_path);
                    found != bindings->script_textures->end() &&
                    bindings->renderer->IsTextureValid(found->second)) {
                    texture = found->second;
                } else {
                    const auto asset = bindings->assets->Load(relative_path);
                    if (!asset) {
                        return PushBoolErrorTuple(
                            state, false, bindings->assets->GetLastError());
                    }
                    const auto* data = bindings->assets->Get(asset);
                    if (!data) {
                        const bool unloaded = bindings->assets->Unload(asset);
                        return PushBoolErrorTuple(
                            state, false,
                            std::string{"AssetManager returned an invalid image."} +
                                (unloaded
                                     ? std::string{}
                                     : " Cleanup failed: " +
                                           bindings->assets->GetLastError()));
                    }
                    auto extension =
                        std::filesystem::path{relative_path}.extension().string();
                    std::transform(
                        extension.begin(), extension.end(), extension.begin(),
                        [](unsigned char character) {
                            return static_cast<char>(std::tolower(character));
                        });
                    texture = extension == ".jpg" || extension == ".jpeg"
                        ? bindings->renderer->CreateTextureFromJPEG(
                              data->GetBytes())
                        : extension == ".ktx2"
                            ? bindings->renderer->CreateTextureFromKTX2(
                                  data->GetBytes())
                            : bindings->renderer->CreateTextureFromPNG(
                                  data->GetBytes());
                    const auto renderer_error =
                        bindings->renderer->GetLastError();
                    if (!bindings->assets->Unload(asset)) {
                        if (texture &&
                            !bindings->renderer->DestroyTexture(texture)) {
                            error = "; GPU cleanup failed: " +
                                    bindings->renderer->GetLastError();
                        }
                        return PushBoolErrorTuple(
                            state, false,
                            "Could not release sprite asset: " +
                                bindings->assets->GetLastError() + error);
                    }
                    if (!bindings->renderer->IsTextureValid(texture)) {
                        return PushBoolErrorTuple(
                            state, false,
                            "Could not create sprite texture: " + renderer_error);
                    }
                    bindings->script_textures->insert_or_assign(
                        relative_path, texture);
                }
                Graphics::MeshHandle quad;
                if (!bindings->ensure_script_quad(quad, error)) {
                    return PushBoolErrorTuple(state, false, error);
                }
                auto* renderable =
                    registry.TryGet<Graphics::MeshRender2D>(entity);
                if (!renderable) {
                    renderable =
                        &registry.Emplace<Graphics::MeshRender2D>(entity);
                }
                if (!bindings->world->TryGetTransform(entity)) {
                    bindings->world->AddTransform(entity);
                }
                renderable->mesh = quad;
                renderable->layer = layer;
                renderable->visible = true;
                renderable->asset_id = "stratium://primitives/quad-2d";
                renderable->texture = texture;
                renderable->texture_asset_id = std::move(relative_path);
                renderable->tint = glm::vec4{1.0f};
                return PushBoolErrorTuple(state, true, {});
            });
        SetTableFunction(
            lua, module_index, "is_visible", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                if (!bindings->world->IsAlive(entity)) {
                    lua_pushnil(state);
                    return 1;
                }
                const auto* sprite =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                        entity);
                if (sprite) {
                    lua_pushboolean(state, sprite->visible ? 1 : 0);
                    return 1;
                }
                const auto* mesh =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender>(
                        entity);
                if (mesh) {
                    lua_pushboolean(state, mesh->visible ? 1 : 0);
                    return 1;
                }
                lua_pushnil(state);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_visible", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const bool visible = CheckBool(state, 2);
                if (!bindings->world->IsAlive(entity)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto& registry = bindings->world->GetRegistry();
                if (auto* sprite =
                        registry.TryGet<Graphics::MeshRender2D>(entity)) {
                    sprite->visible = visible;
                    lua_pushboolean(state, 1);
                    return 1;
                }
                if (auto* mesh =
                        registry.TryGet<Graphics::MeshRender>(entity)) {
                    mesh->visible = visible;
                    lua_pushboolean(state, 1);
                    return 1;
                }
                lua_pushboolean(state, 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_layer", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto layer = CheckInt32(state, 2);
                if (!bindings->world->IsAlive(entity)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto* sprite =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                        entity);
                if (!sprite) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                sprite->layer = layer;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_tint", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto tint = CheckVec4(state, 2);
                if (!bindings->world->IsAlive(entity) || !IsValidTint(tint)) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                auto* sprite =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                        entity);
                if (!sprite) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                sprite->tint = tint;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "sprite_play", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const bool loop = CheckBool(state, 2);
                auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                sheet->playing = true;
                sheet->loop = loop;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "sprite_pause", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                sheet->playing = false;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "sprite_set_frame",
            [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto frame = CheckUInt32(state, 2);
                auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet || sheet->frame_count == 0 ||
                    frame >= sheet->frame_count) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                sheet->current_frame = frame;
                sheet->elapsed_seconds = 0.0f;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "sprite_state", [bindings](lua_State* state) {
                const auto entity = CheckEntity(state, 1);
                const auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet) {
                    lua_pushnil(state);
                    return 1;
                }
                lua_newtable(state);
                const int result_index = lua_gettop(state);
                SetTableField(
                    state, result_index, "frame", sheet->current_frame);
                SetTableField(
                    state, result_index, "frame_count", sheet->frame_count);
                SetTableField(
                    state, result_index, "fps", sheet->frames_per_second);
                SetTableField(state, result_index, "playing", sheet->playing);
                SetTableField(state, result_index, "loop", sheet->loop);
                SetTableField(
                    state, result_index, "ping_pong", sheet->ping_pong);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "create_model", [bindings](lua_State* state) {
                const auto root = CheckEntity(state, 1);
                const auto resource_id = CheckUInt64(state, 2);
                if (!bindings->create_model_instance) {
                    return PushBoolErrorTuple(
                        state, false, "Model instancing is unavailable.");
                }
                std::string error;
                if (!bindings->create_model_instance(root, resource_id, error)) {
                    return PushBoolErrorTuple(state, false, error);
                }
                return PushBoolErrorTuple(state, true, {});
            });
        SetTableFunction(
            lua, module_index, "play_animation", [bindings](lua_State* state) {
                const auto root = CheckEntity(state, 1);
                const auto animation_number = CheckUInt32(state, 2);
                const bool loop = CheckBool(state, 3);
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    return PushBoolErrorTuple(
                        state, false, "Entity has no imported model.");
                }
                const auto resource = bindings->model_resources->find(
                    found->second.resource_id);
                if (resource == bindings->model_resources->end() ||
                    animation_number == 0 ||
                    animation_number >
                        resource->second.asset.animations.size()) {
                    return PushBoolErrorTuple(
                        state, false, "Model animation index is invalid.");
                }
                found->second.animation_index = animation_number - 1;
                found->second.animation_time = 0.0f;
                found->second.looping = loop;
                found->second.playing = true;
                found->second.reset_pose = false;
                return PushBoolErrorTuple(state, true, {});
            });
        SetTableFunction(
            lua, module_index, "pause_animation",
            [bindings](lua_State* state) {
                const auto root = CheckEntity(state, 1);
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                found->second.playing = false;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "stop_animation", [bindings](lua_State* state) {
                const auto root = CheckEntity(state, 1);
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    lua_pushboolean(state, 0);
                    return 1;
                }
                found->second.animation_index.reset();
                found->second.animation_time = 0.0f;
                found->second.playing = false;
                found->second.reset_pose = true;
                lua_pushboolean(state, 1);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "animation_state", [bindings](lua_State* state) {
                const auto root = CheckEntity(state, 1);
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    lua_pushnil(state);
                    return 1;
                }
                lua_newtable(state);
                const int result_index = lua_gettop(state);
                SetTableField(
                    state, result_index, "playing", found->second.playing);
                SetTableField(
                    state, result_index, "loop", found->second.looping);
                SetTableField(
                    state, result_index, "time", found->second.animation_time);
                if (found->second.animation_index) {
                    SetTableField(
                        state, result_index, "index",
                        static_cast<std::uint64_t>(
                            *found->second.animation_index + 1));
                }
                return 1;
            });
    }

} // namespace Stratium::Scripting::Detail