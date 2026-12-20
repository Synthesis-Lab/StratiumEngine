#include "StratiumEngine/Core/SceneSerializer.hpp"

#include "StratiumEngine/Graphics/MeshRender.hpp"
#include "StratiumEngine/Graphics/MeshRender2D.hpp"
#include "StratiumEngine/Graphics/SpriteSheet.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <chrono>
#include <cctype>
#include <filesystem>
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
        constexpr std::string_view LuaScriptAssetPrefix = "assets/";

        bool IsValidLuaScriptAssetId(std::string_view asset_id)
        {
            if (!asset_id.starts_with(LuaScriptAssetPrefix) ||
                asset_id.size() <= LuaScriptAssetPrefix.size() + 4 ||
                asset_id.find('\\') != std::string_view::npos ||
                asset_id.find('\0') != std::string_view::npos) {
                return false;
            }
            const std::filesystem::path path{std::string{asset_id}};
            auto extension = path.extension().string();
            std::transform(
                extension.begin(), extension.end(), extension.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                });
            if (extension != ".lua") {
                return false;
            }
            if (path.is_absolute() || path.has_root_name()) {
                return false;
            }
            return std::none_of(
                path.begin(), path.end(), [](const auto& component) {
                    return component == "." || component == "..";
                });
        }

        bool IsValidSpriteSheetAssetId(std::string_view asset_id)
        {
            if (asset_id.empty() ||
                asset_id.find('\\') != std::string_view::npos ||
                asset_id.find('\0') != std::string_view::npos ||
                !asset_id.ends_with(".png.sprites.json")) {
                return false;
            }
            const std::filesystem::path path{std::string{asset_id}};
            return !path.is_absolute() && !path.has_root_name() &&
                std::none_of(
                    path.begin(), path.end(), [](const auto& component) {
                        return component == "." || component == "..";
                    });
        }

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
            bool has_sprite_sheet = false;
            Graphics::SpriteSheet sprite_sheet;
            bool has_rigid_body = false;
            Physics::BodySettings rigid_body;
            bool has_rigid_body_2d = false;
            Physics::Body2DSettings rigid_body_2d;
            bool has_lua_script = false;
            std::string lua_script_asset_id;
            bool lua_script_enabled = true;
            bool has_camera = false;
            Graphics::camera_component camera;
            bool has_light = false;
            Graphics::light_component light;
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

        using Json = nlohmann::json;

        bool IsJsonInteger(const Json& value)
        {
            return value.is_number_integer() || value.is_number_unsigned();
        }

        bool ReadJsonFloat(
            const Json& value, float& result, std::string_view field,
            std::string& error)
        {
            if (!value.is_number()) {
                error = std::string{field} + " must be a number.";
                return false;
            }
            const double number = value.get<double>();
            if (!std::isfinite(number) ||
                number < -std::numeric_limits<float>::max() ||
                number > std::numeric_limits<float>::max()) {
                error = std::string{field} + " must be a finite float.";
                return false;
            }
            result = static_cast<float>(number);
            return true;
        }

        template<std::size_t Size>
        bool ReadJsonFloatArray(
            const Json& value, std::array<float, Size>& result,
            std::string_view field, std::string& error)
        {
            if (!value.is_array() || value.size() != Size) {
                error = std::string{field} + " must contain " +
                        std::to_string(Size) + " numbers.";
                return false;
            }
            for (std::size_t index = 0; index < Size; ++index) {
                if (!ReadJsonFloat(
                        value[index], result[index],
                        std::string{field} + "[" + std::to_string(index) + "]",
                        error)) {
                    return false;
                }
            }
            return true;
        }

        bool ReadJsonString(
            const Json& value, std::string& result, std::string_view field,
            std::string& error)
        {
            if (!value.is_string()) {
                error = std::string{field} + " must be a string.";
                return false;
            }
            result = value.get<std::string>();
            return true;
        }

        bool ReadJsonBool(
            const Json& value, bool& result, std::string_view field,
            std::string& error)
        {
            if (!value.is_boolean()) {
                error = std::string{field} + " must be a boolean.";
                return false;
            }
            result = value.get<bool>();
            return true;
        }

        bool ReadJsonInt32(
            const Json& value, std::int32_t& result, std::string_view field,
            std::string& error)
        {
            if (!IsJsonInteger(value)) {
                error = std::string{field} + " must be a 32-bit integer.";
                return false;
            }
            if (value.is_number_unsigned()) {
                const auto number = value.get<std::uint64_t>();
                if (number >
                    static_cast<std::uint64_t>(
                        std::numeric_limits<std::int32_t>::max())) {
                    error = std::string{field} +
                            " is outside the 32-bit integer range.";
                    return false;
                }
                result = static_cast<std::int32_t>(number);
                return true;
            }
            const auto number = value.get<std::int64_t>();
            if (number < std::numeric_limits<std::int32_t>::min() ||
                number > std::numeric_limits<std::int32_t>::max()) {
                error = std::string{field} + " is outside the 32-bit integer range.";
                return false;
            }
            result = static_cast<std::int32_t>(number);
            return true;
        }

        bool ReadEnum(
            const Json& value,
            std::initializer_list<std::string_view> names,
            unsigned int& result,
            std::string_view field,
            std::string& error)
        {
            if (!value.is_string()) {
                error = std::string{field} + " must be a string.";
                return false;
            }
            const auto name = value.get<std::string>();
            unsigned int index = 0;
            for (const auto candidate : names) {
                if (candidate == name) {
                    result = index;
                    return true;
                }
                ++index;
            }
            error = std::string{field} + " has an unsupported value.";
            return false;
        }

        bool ConvertJsonSceneToLegacy(
            std::string_view input, std::string& legacy, std::string& error)
        {
            error.clear();
            Json document;
            try {
                document = Json::parse(input);
            } catch (const Json::parse_error& exception) {
                error = std::string{"Invalid JSON scene: "} + exception.what();
                return false;
            }

            try {
                if (!document.is_object() ||
                    document.at("format") != "stratium.scene") {
                    error = "JSON scene format identifier is missing or invalid.";
                    return false;
                }
                const auto& version = document.at("version");
                if (!IsJsonInteger(version) ||
                    (version.is_number_unsigned()
                         ? version.get<std::uint64_t>() != 1
                         : version.get<std::int64_t>() != 1)) {
                    error = "Unsupported JSON scene format version.";
                    return false;
                }
                const auto& entities = document.at("entities");
                if (!entities.is_array() ||
                    entities.size() > MaximumSceneEntities) {
                    error =
                        "JSON scene entities must be an array within the supported limit.";
                    return false;
                }
                auto scene_type = World::scene_type::two_dimensional;
                if (document.contains("scene_type")) {
                    if (!document["scene_type"].is_string()) {
                        error = "JSON scene_type must be a string.";
                        return false;
                    }
                    const auto value =
                        document["scene_type"].get<std::string>();
                    if (value == "3d") {
                        scene_type = World::scene_type::three_dimensional;
                    } else if (value != "2d") {
                        error = "JSON scene_type must be '2d' or '3d'.";
                        return false;
                    }
                } else {
                    for (const auto& entity : entities) {
                        if (entity.is_object() && entity.contains("components") &&
                            entity["components"].is_object() &&
                            entity["components"].contains("mesh_render")) {
                            scene_type = World::scene_type::three_dimensional;
                            break;
                        }
                    }
                }

                std::ostringstream stream;
                stream.imbue(std::locale::classic());
                stream << "STRATIUM_SCENE "
                       << SceneSerializer::CurrentVersion << '\n'
                       << "entities " << entities.size() << '\n'
                       << "scene_type "
                       << (scene_type == World::scene_type::two_dimensional
                               ? "2d"
                               : "3d")
                       << '\n'
                       << std::setprecision(
                              std::numeric_limits<float>::max_digits10);
                for (std::size_t index = 0; index < entities.size(); ++index) {
                    const auto field = "entities[" + std::to_string(index) + "]";
                    const auto& entity = entities[index];
                    if (!entity.is_object()) {
                        error = field + " must be an object.";
                        return false;
                    }
                    std::string name;
                    if (!ReadJsonString(
                            entity.at("name"), name, field + ".name", error) ||
                        name.empty()) {
                        if (error.empty()) {
                            error = field + ".name must not be empty.";
                        }
                        return false;
                    }

                    const auto& transform = entity.at("transform");
                    if (!transform.is_object()) {
                        error = field + ".transform must be an object.";
                        return false;
                    }
                    std::array<float, 3> position{};
                    std::array<float, 4> rotation{};
                    std::array<float, 3> scale{};
                    if (!ReadJsonFloatArray(
                            transform.at("position"), position,
                            field + ".transform.position", error) ||
                        !ReadJsonFloatArray(
                            transform.at("rotation"), rotation,
                            field + ".transform.rotation", error) ||
                        !ReadJsonFloatArray(
                            transform.at("scale"), scale,
                            field + ".transform.scale", error)) {
                        return false;
                    }

                    std::int64_t parent = NoParent;
                    const auto& parent_value = entity.at("parent");
                    if (!parent_value.is_null()) {
                        if (!IsJsonInteger(parent_value)) {
                            error = field + ".parent must be an integer or null; found " +
                                    parent_value.dump() + ".";
                            return false;
                        }
                        if (parent_value.is_number_unsigned() &&
                            parent_value.get<std::uint64_t>() >
                                static_cast<std::uint64_t>(
                                    std::numeric_limits<std::int64_t>::max())) {
                            error = field + ".parent is outside the supported range.";
                            return false;
                        }
                        parent = parent_value.get<std::int64_t>();
                    }

                    std::string mesh_3d_id;
                    bool mesh_3d_visible = true;
                    std::string mesh_2d_id;
                    std::int32_t mesh_2d_layer = 0;
                    bool mesh_2d_visible = true;
                    std::string texture_2d_id;
                    std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
                    bool has_rigid_body = false;
                    unsigned int rigid_shape = 0;
                    unsigned int rigid_motion = 0;
                    std::array<float, 3> rigid_half_extents{};
                    float rigid_radius = 0.0f;
                    float rigid_mass = 0.0f;
                    float rigid_friction = 0.0f;
                    float rigid_restitution = 0.0f;
                    bool has_rigid_body_2d = false;
                    unsigned int rigid_2d_shape = 0;
                    unsigned int rigid_2d_motion = 0;
                    std::array<float, 2> rigid_2d_half_extents{};
                    float rigid_2d_radius = 0.0f;
                    float rigid_2d_density = 0.0f;
                    float rigid_2d_friction = 0.0f;
                    float rigid_2d_restitution = 0.0f;
                    float rigid_2d_gravity_scale = 0.0f;
                    bool rigid_2d_fixed_rotation = false;
                    bool has_lua_script = false;
                    std::string lua_script_id;
                    bool lua_script_enabled = true;
                    bool has_camera = false;
                    Graphics::camera_component camera;
                    bool has_light = false;
                    Graphics::light_component light;
                    bool has_sprite_sheet = false;
                    Graphics::SpriteSheet sprite_sheet;

                    const auto& components = entity.at("components");
                    if (!components.is_object()) {
                        error = field + ".components must be an object.";
                        return false;
                    }
                    if (const auto it = components.find("mesh_render");
                        it != components.end() && !it->is_null()) {
                        const auto component_field = field + ".components.mesh_render";
                        if (!it->is_object() ||
                            !ReadJsonString(
                                it->at("asset_id"), mesh_3d_id,
                                component_field + ".asset_id", error) ||
                            mesh_3d_id.empty() ||
                            !ReadJsonBool(
                                it->at("visible"), mesh_3d_visible,
                                component_field + ".visible", error)) {
                            if (error.empty()) {
                                error = component_field + " is invalid.";
                            }
                            return false;
                        }
                    }
                    if (const auto it = components.find("mesh_render_2d");
                        it != components.end() && !it->is_null()) {
                        const auto component_field =
                            field + ".components.mesh_render_2d";
                        if (!it->is_object() ||
                            !ReadJsonString(
                                it->at("asset_id"), mesh_2d_id,
                                component_field + ".asset_id", error) ||
                            mesh_2d_id.empty() ||
                            !ReadJsonInt32(
                                it->at("layer"), mesh_2d_layer,
                                component_field + ".layer", error) ||
                            !ReadJsonBool(
                                it->at("visible"), mesh_2d_visible,
                                component_field + ".visible", error) ||
                            !ReadJsonString(
                                it->at("texture_asset_id"), texture_2d_id,
                                component_field + ".texture_asset_id", error) ||
                            !ReadJsonFloatArray(
                                it->at("tint"), tint,
                                component_field + ".tint", error)) {
                            if (error.empty()) {
                                error = component_field + " is invalid.";
                            }
                            return false;
                        }
                    }
                    if (const auto it = components.find("rigid_body");
                        it != components.end() && !it->is_null()) {
                        const auto component_field =
                            field + ".components.rigid_body";
                        has_rigid_body = true;
                        if (!it->is_object() ||
                            !ReadEnum(
                                it->at("shape"), {"box", "sphere"},
                                rigid_shape, component_field + ".shape", error) ||
                            !ReadEnum(
                                it->at("motion"),
                                {"static", "kinematic", "dynamic"},
                                rigid_motion, component_field + ".motion", error) ||
                            !ReadJsonFloatArray(
                                it->at("half_extents"), rigid_half_extents,
                                component_field + ".half_extents", error) ||
                            !ReadJsonFloat(
                                it->at("radius"), rigid_radius,
                                component_field + ".radius", error) ||
                            !ReadJsonFloat(
                                it->at("mass"), rigid_mass,
                                component_field + ".mass", error) ||
                            !ReadJsonFloat(
                                it->at("friction"), rigid_friction,
                                component_field + ".friction", error) ||
                            !ReadJsonFloat(
                                it->at("restitution"), rigid_restitution,
                                component_field + ".restitution", error)) {
                            if (error.empty()) {
                                error = component_field + " is invalid.";
                            }
                            return false;
                        }
                    }
                    if (const auto it = components.find("sprite_sheet");
                        it != components.end() && !it->is_null()) {
                        const auto component_field =
                            field + ".components.sprite_sheet";
                        std::int32_t columns = 0;
                        std::int32_t rows = 0;
                        std::int32_t frame_count = 0;
                        std::int32_t current_frame = 0;
                        has_sprite_sheet = true;
                        if (!it->is_object() ||
                            !ReadJsonString(
                                it->at("metadata_asset_id"),
                                sprite_sheet.metadata_asset_id,
                                component_field + ".metadata_asset_id", error) ||
                            !ReadJsonInt32(
                                it->at("columns"), columns,
                                component_field + ".columns", error) ||
                            !ReadJsonInt32(
                                it->at("rows"), rows,
                                component_field + ".rows", error) ||
                            !ReadJsonInt32(
                                it->at("frame_count"), frame_count,
                                component_field + ".frame_count", error) ||
                            !ReadJsonInt32(
                                it->at("current_frame"), current_frame,
                                component_field + ".current_frame", error) ||
                            !ReadJsonFloat(
                                it->at("frames_per_second"),
                                sprite_sheet.frames_per_second,
                                component_field + ".frames_per_second",
                                error) ||
                            !ReadJsonBool(
                                it->at("loop"), sprite_sheet.loop,
                                component_field + ".loop", error) ||
                            !ReadJsonBool(
                                it->at("ping_pong"), sprite_sheet.ping_pong,
                                component_field + ".ping_pong", error) ||
                            !ReadJsonBool(
                                it->at("reverse"), sprite_sheet.reverse,
                                component_field + ".reverse", error) ||
                            !ReadJsonBool(
                                it->at("playing"), sprite_sheet.playing,
                                component_field + ".playing", error) ||
                            columns <= 0 || rows <= 0 || frame_count <= 0 ||
                            current_frame < 0 ||
                            static_cast<std::uint64_t>(frame_count) >
                                static_cast<std::uint64_t>(columns) *
                                    static_cast<std::uint64_t>(rows) ||
                            current_frame >= frame_count ||
                            !IsValidSpriteSheetAssetId(
                                sprite_sheet.metadata_asset_id) ||
                            !std::isfinite(sprite_sheet.frames_per_second) ||
                            sprite_sheet.frames_per_second < 0.0f) {
                            if (error.empty()) {
                                error = component_field +
                                        " contains invalid frame settings.";
                            }
                            return false;
                        }
                        sprite_sheet.columns =
                            static_cast<std::uint32_t>(columns);
                        sprite_sheet.rows =
                            static_cast<std::uint32_t>(rows);
                        sprite_sheet.frame_count =
                            static_cast<std::uint32_t>(frame_count);
                        sprite_sheet.current_frame =
                            static_cast<std::uint32_t>(current_frame);
                    }
                    if (const auto it = components.find("rigid_body_2d");
                        it != components.end() && !it->is_null()) {
                        const auto component_field =
                            field + ".components.rigid_body_2d";
                        has_rigid_body_2d = true;
                        if (!it->is_object() ||
                            !ReadEnum(
                                it->at("shape"), {"box", "circle"},
                                rigid_2d_shape, component_field + ".shape", error) ||
                            !ReadEnum(
                                it->at("motion"),
                                {"static", "kinematic", "dynamic"},
                                rigid_2d_motion, component_field + ".motion", error) ||
                            !ReadJsonFloatArray(
                                it->at("half_extents"), rigid_2d_half_extents,
                                component_field + ".half_extents", error) ||
                            !ReadJsonFloat(
                                it->at("radius"), rigid_2d_radius,
                                component_field + ".radius", error) ||
                            !ReadJsonFloat(
                                it->at("density"), rigid_2d_density,
                                component_field + ".density", error) ||
                            !ReadJsonFloat(
                                it->at("friction"), rigid_2d_friction,
                                component_field + ".friction", error) ||
                            !ReadJsonFloat(
                                it->at("restitution"), rigid_2d_restitution,
                                component_field + ".restitution", error) ||
                            !ReadJsonFloat(
                                it->at("gravity_scale"),
                                rigid_2d_gravity_scale,
                                component_field + ".gravity_scale", error) ||
                            !ReadJsonBool(
                                it->at("fixed_rotation"),
                                rigid_2d_fixed_rotation,
                                component_field + ".fixed_rotation", error)) {
                            if (error.empty()) {
                                error = component_field + " is invalid.";
                            }
                            return false;
                        }
                    }
                    if (const auto it = components.find("lua_script");
                        it != components.end() && !it->is_null()) {
                        const auto component_field =
                            field + ".components.lua_script";
                        has_lua_script = true;
                        if (!it->is_object() ||
                            !ReadJsonString(
                                it->at("asset_id"), lua_script_id,
                                component_field + ".asset_id", error) ||
                            !ReadJsonBool(
                                it->at("enabled"), lua_script_enabled,
                                component_field + ".enabled", error)) {
                            if (error.empty()) {
                                error = component_field + " is invalid.";
                            }
                            return false;
                        }
                    }
                    if (const auto it = components.find("camera");
                        it != components.end() && !it->is_null()) {
                        const auto component_field =
                            field + ".components.camera";
                        has_camera = true;
                        if (!it->is_object() ||
                            !ReadJsonBool(
                                it->at("primary"), camera.primary,
                                component_field + ".primary", error) ||
                            !ReadJsonFloat(
                                it->at("orthographic_height"),
                                camera.orthographic_height,
                                component_field + ".orthographic_height", error) ||
                            !ReadJsonFloat(
                                it->at("vertical_fov_radians"),
                                camera.vertical_fov_radians,
                                component_field + ".vertical_fov_radians", error) ||
                            !ReadJsonFloat(
                                it->at("near_plane"), camera.near_plane,
                                component_field + ".near_plane", error) ||
                            !ReadJsonFloat(
                                it->at("far_plane"), camera.far_plane,
                                component_field + ".far_plane", error)) {
                            if (error.empty()) {
                                error = component_field + " is invalid.";
                            }
                            return false;
                        }
                    }
                    if (const auto it = components.find("light");
                        it != components.end() && !it->is_null()) {
                        const auto component_field =
                            field + ".components.light";
                        unsigned int light_kind = 0;
                        std::array<float, 3> color{};
                        has_light = true;
                        if (!it->is_object() ||
                            !ReadEnum(
                                it->at("type"), {"directional", "point"},
                                light_kind, component_field + ".type", error) ||
                            !ReadJsonFloatArray(
                                it->at("color"), color,
                                component_field + ".color", error) ||
                            !ReadJsonFloat(
                                it->at("intensity"), light.intensity,
                                component_field + ".intensity", error) ||
                            !ReadJsonBool(
                                it->at("enabled"), light.enabled,
                                component_field + ".enabled", error)) {
                            if (error.empty()) {
                                error = component_field + " is invalid.";
                            }
                            return false;
                        }
                        light.type = light_kind == 0
                            ? Graphics::light_type::directional
                            : Graphics::light_type::point;
                        light.color = {color[0], color[1], color[2]};
                    }

                    stream << "entity " << index << ' ' << std::quoted(name) << ' '
                           << position[0] << ' ' << position[1] << ' '
                           << position[2] << ' '
                           << rotation[0] << ' ' << rotation[1] << ' '
                           << rotation[2] << ' ' << rotation[3] << ' '
                           << scale[0] << ' ' << scale[1] << ' '
                           << scale[2] << ' ' << parent << ' '
                           << std::quoted(mesh_3d_id) << ' '
                           << mesh_3d_visible << ' '
                           << std::quoted(mesh_2d_id) << ' '
                           << mesh_2d_layer << ' ' << mesh_2d_visible << ' '
                           << std::quoted(texture_2d_id) << ' '
                           << tint[0] << ' ' << tint[1] << ' '
                           << tint[2] << ' ' << tint[3] << ' '
                           << has_rigid_body;
                    if (has_rigid_body) {
                        stream << ' ' << rigid_shape << ' ' << rigid_motion
                               << ' ' << rigid_half_extents[0] << ' '
                               << rigid_half_extents[1] << ' '
                               << rigid_half_extents[2] << ' '
                               << rigid_radius << ' ' << rigid_mass << ' '
                               << rigid_friction << ' ' << rigid_restitution;
                    }
                    stream << ' ' << has_rigid_body_2d;
                    if (has_rigid_body_2d) {
                        stream << ' ' << rigid_2d_shape << ' '
                               << rigid_2d_motion << ' '
                               << rigid_2d_half_extents[0] << ' '
                               << rigid_2d_half_extents[1] << ' '
                               << rigid_2d_radius << ' ' << rigid_2d_density << ' '
                               << rigid_2d_friction << ' '
                               << rigid_2d_restitution << ' '
                               << rigid_2d_gravity_scale << ' '
                               << rigid_2d_fixed_rotation;
                    }
                    stream << ' ' << has_lua_script;
                    if (has_lua_script) {
                        stream << ' ' << std::quoted(lua_script_id) << ' '
                               << lua_script_enabled;
                    }
                    stream << ' ' << has_camera;
                    if (has_camera) {
                        stream << ' ' << camera.primary << ' '
                               << camera.orthographic_height << ' '
                               << camera.vertical_fov_radians << ' '
                               << camera.near_plane << ' '
                               << camera.far_plane;
                    }
                    stream << ' ' << has_light;
                    if (has_light) {
                        stream << ' '
                               << (light.type ==
                                           Graphics::light_type::directional
                                       ? 0
                                       : 1)
                               << ' ' << light.color.r << ' '
                               << light.color.g << ' ' << light.color.b << ' '
                               << light.intensity << ' ' << light.enabled;
                    }
                    stream << ' ' << has_sprite_sheet;
                    if (has_sprite_sheet) {
                        stream << ' '
                               << std::quoted(sprite_sheet.metadata_asset_id)
                               << ' ' << sprite_sheet.columns << ' '
                               << sprite_sheet.rows << ' '
                               << sprite_sheet.frame_count << ' '
                               << sprite_sheet.current_frame << ' '
                               << sprite_sheet.frames_per_second << ' '
                               << sprite_sheet.loop << ' '
                               << sprite_sheet.ping_pong << ' '
                               << sprite_sheet.reverse << ' '
                               << sprite_sheet.playing;
                    }
                    stream << '\n';
                }
                if (!stream) {
                    error = "Could not convert JSON scene to the internal format.";
                    return false;
                }
                legacy = stream.str();
                error.clear();
                return true;
            } catch (const Json::exception& exception) {
                error = std::string{"Invalid JSON scene structure: "} +
                        exception.what();
                return false;
            }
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
                registry.ComponentPoolSize<Graphics::MeshRender2D>() != 0) +
            static_cast<std::size_t>(
                registry.ComponentPoolSize<Graphics::SpriteSheet>() != 0) +
            static_cast<std::size_t>(
                registry.ComponentPoolSize<Graphics::camera_component>() != 0) +
            static_cast<std::size_t>(
                registry.ComponentPoolSize<Graphics::light_component>() != 0) +
            static_cast<std::size_t>(
                registry.ComponentPoolSize<LuaScriptComponent>() != 0);
        if (registry.ActiveComponentPoolCount() > known_active_pool_count) {
            error = "Scene serializer cannot serialize custom ECS component types.";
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
            if (const auto* lua_script =
                    registry.TryGet<LuaScriptComponent>(entity)) {
                if (!IsValidLuaScriptAssetId(lua_script->asset_id)) {
                    error = "Lua Script component requires a valid project asset ID.";
                    return false;
                }
                record.has_lua_script = true;
                record.lua_script_asset_id = lua_script->asset_id;
                record.lua_script_enabled = lua_script->enabled;
            }
            if (const auto* camera =
                    registry.TryGet<Graphics::camera_component>(entity)) {
                record.has_camera = true;
                record.camera = *camera;
            }
            if (const auto* light =
                    registry.TryGet<Graphics::light_component>(entity)) {
                record.has_light = true;
                record.light = *light;
            }
            if (const auto* sprite_sheet =
                    registry.TryGet<Graphics::SpriteSheet>(entity)) {
                record.has_sprite_sheet = true;
                record.sprite_sheet = *sprite_sheet;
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
            if ((world.get_scene_type() == World::scene_type::two_dimensional &&
                 !record.mesh_3d_asset_id.empty()) ||
                (world.get_scene_type() == World::scene_type::three_dimensional &&
                 !record.mesh_2d_asset_id.empty())) {
                error = "Scene contains a renderable that does not match its 2D/3D scene type.";
                return false;
            }
            if (record.has_camera &&
                (!std::isfinite(record.camera.orthographic_height) ||
                 record.camera.orthographic_height <= 0.0f ||
                 !std::isfinite(record.camera.vertical_fov_radians) ||
                 record.camera.vertical_fov_radians <= 0.0f ||
                 record.camera.vertical_fov_radians >= 3.14159265358979323846f ||
                 !std::isfinite(record.camera.near_plane) ||
                 record.camera.near_plane <= 0.0f ||
                 !std::isfinite(record.camera.far_plane) ||
                 record.camera.far_plane <= record.camera.near_plane)) {
                error = "Scene contains invalid Camera component settings.";
                return false;
            }
            if (record.has_light &&
                (!IsFinite(record.light.color) ||
                 record.light.color.x < 0.0f ||
                 record.light.color.y < 0.0f ||
                 record.light.color.z < 0.0f ||
                 !std::isfinite(record.light.intensity) ||
                 record.light.intensity < 0.0f)) {
                error = "Scene contains invalid Light component settings.";
                return false;
            }
            if (record.has_sprite_sheet &&
                (record.sprite_sheet.metadata_asset_id.empty() ||
                 !IsValidSpriteSheetAssetId(
                     record.sprite_sheet.metadata_asset_id) ||
                 record.sprite_sheet.columns == 0 ||
                 record.sprite_sheet.rows == 0 ||
                 record.sprite_sheet.frame_count == 0 ||
                 record.sprite_sheet.frame_count >
                     static_cast<std::uint64_t>(
                         record.sprite_sheet.columns) *
                         static_cast<std::uint64_t>(
                             record.sprite_sheet.rows) ||
                 record.sprite_sheet.current_frame >=
                     record.sprite_sheet.frame_count ||
                 !std::isfinite(record.sprite_sheet.frames_per_second) ||
                 record.sprite_sheet.frames_per_second < 0.0f)) {
                error = "Scene contains invalid Sprite Sheet component settings.";
                return false;
            }
            records.push_back(std::move(record));
        }

        const auto motion_name = [](Physics::BodyMotion motion) {
            switch (motion) {
            case Physics::BodyMotion::Static:
                return "static";
            case Physics::BodyMotion::Kinematic:
                return "kinematic";
            case Physics::BodyMotion::Dynamic:
                return "dynamic";
            }
            return "static";
        };
        const auto motion_2d_name = [](Physics::Body2DMotion motion) {
            switch (motion) {
            case Physics::Body2DMotion::Static:
                return "static";
            case Physics::Body2DMotion::Kinematic:
                return "kinematic";
            case Physics::Body2DMotion::Dynamic:
                return "dynamic";
            }
            return "static";
        };

        Json document{
            {"format", "stratium.scene"},
            {"version", 1},
            {"scene_type",
                world.get_scene_type() == World::scene_type::two_dimensional
                    ? "2d"
                    : "3d"},
            {"entities", Json::array()}};
        for (const auto& record : records) {
            Json entity{
                {"name", record.name},
                {"parent", record.parent < 0
                     ? Json(nullptr)
                     : Json(record.parent)},
                {"transform",
                    {
                        {"position",
                            {record.position.x, record.position.y,
                             record.position.z}},
                        {"rotation",
                            {record.rotation.x, record.rotation.y,
                             record.rotation.z, record.rotation.w}},
                        {"scale",
                            {record.scale.x, record.scale.y, record.scale.z}}}},
                {"components", Json::object()}};
            auto& components = entity["components"];

            if (!record.mesh_3d_asset_id.empty()) {
                components["mesh_render"] = {
                    {"asset_id", record.mesh_3d_asset_id},
                    {"visible", record.mesh_3d_visible}};
            }
            if (!record.mesh_2d_asset_id.empty()) {
                components["mesh_render_2d"] = {
                    {"asset_id", record.mesh_2d_asset_id},
                    {"layer", record.mesh_2d_layer},
                    {"visible", record.mesh_2d_visible},
                    {"texture_asset_id", record.texture_2d_asset_id},
                    {"tint",
                        {record.sprite_tint.r, record.sprite_tint.g,
                         record.sprite_tint.b, record.sprite_tint.a}}};
            }
            if (record.has_camera) {
                components["camera"] = {
                    {"primary", record.camera.primary},
                    {"orthographic_height", record.camera.orthographic_height},
                    {"vertical_fov_radians",
                        record.camera.vertical_fov_radians},
                    {"near_plane", record.camera.near_plane},
                    {"far_plane", record.camera.far_plane}};
            }
            if (record.has_light) {
                components["light"] = {
                    {"type",
                        record.light.type == Graphics::light_type::directional
                            ? "directional"
                            : "point"},
                    {"color",
                        {record.light.color.r, record.light.color.g,
                         record.light.color.b}},
                    {"intensity", record.light.intensity},
                    {"enabled", record.light.enabled}};
            }
            if (record.has_sprite_sheet) {
                components["sprite_sheet"] = {
                    {"metadata_asset_id",
                     record.sprite_sheet.metadata_asset_id},
                    {"columns", record.sprite_sheet.columns},
                    {"rows", record.sprite_sheet.rows},
                    {"frame_count", record.sprite_sheet.frame_count},
                    {"current_frame", record.sprite_sheet.current_frame},
                    {"frames_per_second",
                     record.sprite_sheet.frames_per_second},
                    {"loop", record.sprite_sheet.loop},
                    {"ping_pong", record.sprite_sheet.ping_pong},
                    {"reverse", record.sprite_sheet.reverse},
                    {"playing", record.sprite_sheet.playing}};
            }
            if (record.has_rigid_body) {
                const auto& body = record.rigid_body;
                components["rigid_body"] = {
                    {"shape", body.shape == Physics::ShapeType::Box
                         ? "box"
                         : "sphere"},
                    {"motion", motion_name(body.motion)},
                    {"half_extents",
                        {body.half_extents.x, body.half_extents.y,
                         body.half_extents.z}},
                    {"radius", body.radius},
                    {"mass", body.mass},
                    {"friction", body.friction},
                    {"restitution", body.restitution}};
            }
            if (record.has_rigid_body_2d) {
                const auto& body = record.rigid_body_2d;
                components["rigid_body_2d"] = {
                    {"shape", body.shape == Physics::Shape2DType::Box
                         ? "box"
                         : "circle"},
                    {"motion", motion_2d_name(body.motion)},
                    {"half_extents",
                        {body.half_extents.x, body.half_extents.y}},
                    {"radius", body.radius},
                    {"density", body.density},
                    {"friction", body.friction},
                    {"restitution", body.restitution},
                    {"gravity_scale", body.gravity_scale},
                    {"fixed_rotation", body.fixed_rotation}};
            }
            if (record.has_lua_script) {
                components["lua_script"] = {
                    {"asset_id", record.lua_script_asset_id},
                    {"enabled", record.lua_script_enabled}};
            }
            document["entities"].push_back(std::move(entity));
        }

        try {
            output = document.dump(2) + '\n';
        } catch (const Json::exception& exception) {
            error = std::string{"Failed to serialize scene JSON: "} +
                    exception.what();
            return false;
        }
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
        const auto first_content = input.find_first_not_of(" \t\n\r");
        if (first_content != std::string_view::npos &&
            input[first_content] == '{') {
            std::string legacy_scene;
            if (!ConvertJsonSceneToLegacy(input, legacy_scene, error)) {
                return false;
            }
            return Deserialize(world, legacy_scene, error);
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
        if (version != 1 && version != 2 && version != 3 && version != 4 &&
            version != 5 && version != 6 && version != CurrentVersion) {
            error = "Unsupported scene format version: " + std::to_string(version);
            return false;
        }
        if (!(stream >> entities_label >> entity_count) || entities_label != "entities" ||
            entity_count > MaximumSceneEntities) {
            error = "Scene entity count is missing, invalid, or exceeds the supported limit.";
            return false;
        }
        World::scene_type world_scene_type = World::scene_type::two_dimensional;
        if (version >= 6) {
            std::string scene_type_label;
            std::string scene_type_value;
            if (!(stream >> scene_type_label >> scene_type_value) ||
                scene_type_label != "scene_type" ||
                (scene_type_value != "2d" && scene_type_value != "3d")) {
                error = "Scene type is missing or invalid.";
                return false;
            }
            world_scene_type = scene_type_value == "3d"
                ? World::scene_type::three_dimensional
                : World::scene_type::two_dimensional;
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
                if (version >= 5) {
                    if (!(stream >> record.has_lua_script)) {
                        error = "Scene contains malformed Lua Script component data.";
                        return false;
                    }
                    if (record.has_lua_script) {
                        if (!(stream >> std::quoted(record.lua_script_asset_id) >>
                                record.lua_script_enabled) ||
                            !IsValidLuaScriptAssetId(record.lua_script_asset_id)) {
                            error = "Scene contains an invalid Lua Script asset reference.";
                            return false;
                        }
                    }
                    if (version >= 6) {
                        if (!(stream >> record.has_camera)) {
                            error = "Scene contains malformed Camera component data.";
                            return false;
                        }
                        if (record.has_camera &&
                            !(stream >> record.camera.primary >>
                                record.camera.orthographic_height >>
                                record.camera.vertical_fov_radians >>
                                record.camera.near_plane >>
                                record.camera.far_plane)) {
                            error = "Scene contains malformed Camera settings.";
                            return false;
                        }
                        if (!(stream >> record.has_light)) {
                            error = "Scene contains malformed Light component data.";
                            return false;
                        }
                        if (record.has_light) {
                            unsigned int light_kind = 0;
                            if (!(stream >> light_kind >>
                                    record.light.color.r >>
                                    record.light.color.g >>
                                    record.light.color.b >>
                                    record.light.intensity >>
                                    record.light.enabled) ||
                                light_kind > 1) {
                                error = "Scene contains malformed Light settings.";
                                return false;
                            }
                            record.light.type = light_kind == 0
                                ? Graphics::light_type::directional
                                : Graphics::light_type::point;
                        }
                        if (version >= 7) {
                            if (!(stream >> record.has_sprite_sheet)) {
                                error =
                                    "Scene contains malformed Sprite Sheet component data.";
                                return false;
                            }
                            if (record.has_sprite_sheet) {
                                auto& sheet = record.sprite_sheet;
                                if (!(stream >>
                                        std::quoted(sheet.metadata_asset_id) >>
                                        sheet.columns >> sheet.rows >>
                                        sheet.frame_count >>
                                        sheet.current_frame >>
                                        sheet.frames_per_second >> sheet.loop >>
                                        sheet.ping_pong >> sheet.reverse >>
                                        sheet.playing) ||
                                    sheet.columns == 0 || sheet.rows == 0 ||
                                    sheet.frame_count == 0 ||
                                                    sheet.frame_count >
                                                        static_cast<std::uint64_t>(
                                                            sheet.columns) *
                                                            static_cast<std::uint64_t>(
                                                                sheet.rows) ||
                                    sheet.current_frame >= sheet.frame_count ||
                                    !IsValidSpriteSheetAssetId(
                                        sheet.metadata_asset_id) ||
                                    !std::isfinite(sheet.frames_per_second) ||
                                    sheet.frames_per_second < 0.0f) {
                                    error =
                                        "Scene contains invalid Sprite Sheet settings.";
                                    return false;
                                }
                            }
                        }
                    }
                }
            }
            ids_seen[id] = true;
            records[id] = std::move(record);
        }
        if (version < 6) {
            bool has_2d_mesh = false;
            bool has_3d_mesh = false;
            for (const auto& record : records) {
                has_2d_mesh = has_2d_mesh || !record.mesh_2d_asset_id.empty();
                has_3d_mesh = has_3d_mesh || !record.mesh_3d_asset_id.empty();
            }
            if (has_2d_mesh && has_3d_mesh) {
                error = "Legacy scene mixes 2D and 3D renderables.";
                return false;
            }
            if (has_3d_mesh) {
                world_scene_type = World::scene_type::three_dimensional;
            }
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
            if ((world_scene_type == World::scene_type::two_dimensional &&
                 !record.mesh_3d_asset_id.empty()) ||
                (world_scene_type == World::scene_type::three_dimensional &&
                 !record.mesh_2d_asset_id.empty())) {
                error = "Scene contains a renderable that does not match its 2D/3D scene type.";
                return false;
            }
            if (record.has_camera &&
                (!std::isfinite(record.camera.orthographic_height) ||
                 record.camera.orthographic_height <= 0.0f ||
                 !std::isfinite(record.camera.vertical_fov_radians) ||
                 record.camera.vertical_fov_radians <= 0.0f ||
                 record.camera.vertical_fov_radians >= 3.14159265358979323846f ||
                 !std::isfinite(record.camera.near_plane) ||
                 record.camera.near_plane <= 0.0f ||
                 !std::isfinite(record.camera.far_plane) ||
                 record.camera.far_plane <= record.camera.near_plane)) {
                error = "Scene contains invalid Camera component settings.";
                return false;
            }
            if (record.has_light &&
                (!IsFinite(record.light.color) ||
                 record.light.color.x < 0.0f ||
                 record.light.color.y < 0.0f ||
                 record.light.color.z < 0.0f ||
                 !std::isfinite(record.light.intensity) ||
                 record.light.intensity < 0.0f)) {
                error = "Scene contains invalid Light component settings.";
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
        staging_world.set_scene_type(world_scene_type);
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
                if (record.has_lua_script) {
                    staging_world.GetRegistry().Emplace<LuaScriptComponent>(
                        entity,
                        LuaScriptComponent{
                            record.lua_script_asset_id,
                            record.lua_script_enabled});
                }
                if (record.has_camera) {
                    staging_world.GetRegistry().Emplace<
                        Graphics::camera_component>(entity, record.camera);
                }
                if (record.has_light) {
                    staging_world.GetRegistry().Emplace<
                        Graphics::light_component>(entity, record.light);
                }
                if (record.has_sprite_sheet) {
                    staging_world.GetRegistry().Emplace<
                        Graphics::SpriteSheet>(
                            entity, record.sprite_sheet);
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
        world.set_scene_type(staging_world.get_scene_type());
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
