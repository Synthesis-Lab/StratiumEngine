#include "ScriptEngineGraphicsBindings.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <tuple>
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

    sol::table CreateGraphicsModule(
        sol::state& lua, GraphicsBindingContext context)
    {
        const auto bindings =
            std::make_shared<GraphicsBindingContext>(std::move(context));
        auto module = lua.create_table();
        module.set_function("is_available", [bindings] {
            return bindings->renderer && bindings->renderer->IsInitialized();
        });
        module.set_function(
            "create_quad",
            [bindings](ECS::Entity entity, const glm::vec4& tint,
                       std::int32_t layer) {
                if (!IsValidTint(tint) || !bindings->world->IsAlive(entity)) {
                    return std::tuple{
                        false, std::string{"Entity and tint must be valid."}};
                }
                if (bindings->world->get_scene_type() !=
                    World::scene_type::two_dimensional) {
                    return std::tuple{
                        false,
                        std::string{"Quads can only be created in 2D scenes."}};
                }
                Graphics::MeshHandle quad;
                std::string error;
                if (!bindings->ensure_script_quad(quad, error)) {
                    return std::tuple{false, std::move(error)};
                }
                auto& registry = bindings->world->GetRegistry();
                if (registry.Has<Graphics::MeshRender>(entity)) {
                    return std::tuple{
                        false,
                        std::string{
                            "Entity already has a 3D render component."}};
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
                return std::tuple{true, std::string{}};
            });
        module.set_function(
            "create_sprite",
            [bindings](ECS::Entity entity, const std::string& asset_id,
                       std::int32_t layer) {
                if (!bindings->world->IsAlive(entity)) {
                    return std::tuple{
                        false, std::string{"Entity is not alive."}};
                }
                if (!bindings->assets || !bindings->assets->IsInitialized()) {
                    return std::tuple{
                        false, std::string{"AssetManager is unavailable."}};
                }
                if (!bindings->renderer ||
                    !bindings->renderer->IsInitialized()) {
                    return std::tuple{
                        false, std::string{"Renderer is unavailable."}};
                }
                if (bindings->world->get_scene_type() !=
                    World::scene_type::two_dimensional) {
                    return std::tuple{
                        false,
                        std::string{
                            "Sprites can only be created in 2D scenes."}};
                }
                std::filesystem::path absolute_path;
                std::string relative_path;
                std::string error;
                if (!bindings->resolve_project_asset(
                        asset_id, {".png", ".jpg", ".jpeg", ".ktx2"},
                        128u * 1024u * 1024u, absolute_path, relative_path,
                        error)) {
                    return std::tuple{false, std::move(error)};
                }
                auto& registry = bindings->world->GetRegistry();
                if (registry.Has<Graphics::MeshRender>(entity)) {
                    return std::tuple{
                        false,
                        std::string{
                            "Entity already has a 3D render component."}};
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
                        return std::tuple{
                            false, bindings->assets->GetLastError()};
                    }
                    const auto* data = bindings->assets->Get(asset);
                    if (!data) {
                        const bool unloaded = bindings->assets->Unload(asset);
                        return std::tuple{
                            false,
                            std::string{"AssetManager returned an invalid image."} +
                                (unloaded
                                     ? std::string{}
                                     : " Cleanup failed: " +
                                           bindings->assets->GetLastError())};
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
                        return std::tuple{
                            false,
                            "Could not release sprite asset: " +
                                bindings->assets->GetLastError() + error};
                    }
                    if (!bindings->renderer->IsTextureValid(texture)) {
                        return std::tuple{
                            false,
                            "Could not create sprite texture: " + renderer_error};
                    }
                    bindings->script_textures->insert_or_assign(
                        relative_path, texture);
                }
                Graphics::MeshHandle quad;
                if (!bindings->ensure_script_quad(quad, error)) {
                    return std::tuple{false, std::move(error)};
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
                return std::tuple{true, std::string{}};
            });
        module.set_function(
            "is_visible", [&lua, bindings](ECS::Entity entity) -> sol::object {
                if (!bindings->world->IsAlive(entity)) {
                    return sol::make_object(lua, sol::nil);
                }
                const auto* sprite =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                        entity);
                if (sprite) {
                    return sol::make_object(lua, sprite->visible);
                }
                const auto* mesh =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender>(
                        entity);
                return mesh
                    ? sol::make_object(lua, mesh->visible)
                    : sol::make_object(lua, sol::nil);
            });
        module.set_function(
            "set_visible", [bindings](ECS::Entity entity, bool visible) {
                if (!bindings->world->IsAlive(entity)) {
                    return false;
                }
                auto& registry = bindings->world->GetRegistry();
                if (auto* sprite =
                        registry.TryGet<Graphics::MeshRender2D>(entity)) {
                    sprite->visible = visible;
                    return true;
                }
                if (auto* mesh =
                        registry.TryGet<Graphics::MeshRender>(entity)) {
                    mesh->visible = visible;
                    return true;
                }
                return false;
            });
        module.set_function(
            "set_layer", [bindings](ECS::Entity entity, std::int32_t layer) {
                if (!bindings->world->IsAlive(entity)) {
                    return false;
                }
                auto* sprite =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                        entity);
                if (!sprite) {
                    return false;
                }
                sprite->layer = layer;
                return true;
            });
        module.set_function(
            "set_tint",
            [bindings](ECS::Entity entity, const glm::vec4& tint) {
                if (!bindings->world->IsAlive(entity) || !IsValidTint(tint)) {
                    return false;
                }
                auto* sprite =
                    bindings->world->GetRegistry().TryGet<Graphics::MeshRender2D>(
                        entity);
                if (!sprite) {
                    return false;
                }
                sprite->tint = tint;
                return true;
            });
        module.set_function(
            "sprite_play", [bindings](ECS::Entity entity, bool loop) {
                auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet) {
                    return false;
                }
                sheet->playing = true;
                sheet->loop = loop;
                return true;
            });
        module.set_function(
            "sprite_pause", [bindings](ECS::Entity entity) {
                auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet) {
                    return false;
                }
                sheet->playing = false;
                return true;
            });
        module.set_function(
            "sprite_set_frame",
            [bindings](ECS::Entity entity, std::uint32_t frame) {
                auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet || sheet->frame_count == 0 ||
                    frame >= sheet->frame_count) {
                    return false;
                }
                sheet->current_frame = frame;
                sheet->elapsed_seconds = 0.0f;
                return true;
            });
        module.set_function(
            "sprite_state", [&lua, bindings](ECS::Entity entity) -> sol::object {
                const auto* sheet = bindings->world->GetRegistry().TryGet<
                    Graphics::SpriteSheet>(entity);
                if (!sheet) {
                    return sol::make_object(lua, sol::nil);
                }
                auto result = lua.create_table();
                result["frame"] = sheet->current_frame;
                result["frame_count"] = sheet->frame_count;
                result["fps"] = sheet->frames_per_second;
                result["playing"] = sheet->playing;
                result["loop"] = sheet->loop;
                result["ping_pong"] = sheet->ping_pong;
                return sol::make_object(lua, result);
            });
        module.set_function(
            "create_model",
            [bindings](ECS::Entity root, std::uint64_t resource_id) {
                if (!bindings->create_model_instance) {
                    return std::tuple{
                        false, std::string{"Model instancing is unavailable."}};
                }
                std::string error;
                if (!bindings->create_model_instance(root, resource_id, error)) {
                    return std::tuple{false, std::move(error)};
                }
                return std::tuple{true, std::string{}};
            });
        module.set_function(
            "play_animation",
            [bindings](ECS::Entity root, std::uint32_t animation_number,
                       bool loop) {
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    return std::tuple{
                        false, std::string{"Entity has no imported model."}};
                }
                const auto resource = bindings->model_resources->find(
                    found->second.resource_id);
                if (resource == bindings->model_resources->end() ||
                    animation_number == 0 ||
                    animation_number >
                        resource->second.asset.animations.size()) {
                    return std::tuple{
                        false, std::string{"Model animation index is invalid."}};
                }
                found->second.animation_index = animation_number - 1;
                found->second.animation_time = 0.0f;
                found->second.looping = loop;
                found->second.playing = true;
                found->second.reset_pose = false;
                return std::tuple{true, std::string{}};
            });
        module.set_function(
            "pause_animation", [bindings](ECS::Entity root) {
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    return false;
                }
                found->second.playing = false;
                return true;
            });
        module.set_function(
            "stop_animation", [bindings](ECS::Entity root) {
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    return false;
                }
                found->second.animation_index.reset();
                found->second.animation_time = 0.0f;
                found->second.playing = false;
                found->second.reset_pose = true;
                return true;
            });
        module.set_function(
            "animation_state",
            [&lua, bindings](ECS::Entity root) -> sol::object {
                const auto found = bindings->model_instances->find(
                    MakeEntityKey(root));
                if (found == bindings->model_instances->end()) {
                    return sol::make_object(lua, sol::nil);
                }
                auto result = lua.create_table();
                result["playing"] = found->second.playing;
                result["loop"] = found->second.looping;
                result["time"] = found->second.animation_time;
                if (found->second.animation_index) {
                    result["index"] = *found->second.animation_index + 1;
                }
                return sol::make_object(lua, result);
            });
        return module;
    }

} // namespace Stratium::Scripting::Detail