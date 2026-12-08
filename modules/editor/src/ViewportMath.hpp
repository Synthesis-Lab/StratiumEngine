#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace Stratium::Editor::Detail {

    struct ViewportRay {
        glm::vec3 origin{0.0f};
        glm::vec3 direction{0.0f};
    };

    struct ViewportBounds {
        glm::vec3 minimum{0.0f};
        glm::vec3 maximum{0.0f};
    };

    struct ViewportPickTarget {
        glm::mat4 world_transform{1.0f};
        ViewportBounds local_bounds;
        std::int32_t layer = 0;
        bool visible = true;
    };

    namespace ViewportMath {

        inline bool IsFinite(float value)
        {
            return std::isfinite(value);
        }

        inline bool IsFinite(const glm::vec2& value)
        {
            return IsFinite(value.x) && IsFinite(value.y);
        }

        inline bool IsFinite(const glm::vec3& value)
        {
            return IsFinite(value.x) && IsFinite(value.y) &&
                   IsFinite(value.z);
        }

        inline bool IsFinite(const glm::vec4& value)
        {
            return IsFinite(value.x) && IsFinite(value.y) &&
                   IsFinite(value.z) && IsFinite(value.w);
        }

        inline bool IsFinite(const glm::mat4& value)
        {
            for (std::size_t column = 0; column < 4; ++column) {
                if (!IsFinite(value[static_cast<glm::length_t>(column)])) {
                    return false;
                }
            }
            return true;
        }

        inline bool IsValidBounds(const ViewportBounds& bounds)
        {
            return IsFinite(bounds.minimum) && IsFinite(bounds.maximum) &&
                   glm::all(glm::lessThanEqual(
                       bounds.minimum, bounds.maximum));
        }

        inline bool MakeRay(
            const glm::vec2& mouse_position,
            const glm::vec2& viewport_position,
            const glm::vec2& viewport_size,
            const glm::mat4& view_projection,
            ViewportRay& ray)
        {
            if (!IsFinite(mouse_position) || !IsFinite(viewport_position) ||
                !IsFinite(viewport_size) || viewport_size.x <= 0.0f ||
                viewport_size.y <= 0.0f || !IsFinite(view_projection)) {
                return false;
            }

            const glm::vec2 uv =
                (mouse_position - viewport_position) / viewport_size;
            if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f) {
                return false;
            }

            const float determinant = glm::determinant(view_projection);
            if (!IsFinite(determinant) || std::abs(determinant) <= 1.0e-8f) {
                return false;
            }
            const glm::mat4 inverse_view_projection =
                glm::inverse(view_projection);
            if (!IsFinite(inverse_view_projection)) {
                return false;
            }

            const float ndc_x = uv.x * 2.0f - 1.0f;
            const float ndc_y = 1.0f - uv.y * 2.0f;
            const glm::vec4 near_clip =
                inverse_view_projection * glm::vec4{ndc_x, ndc_y, 0.0f, 1.0f};
            const glm::vec4 far_clip =
                inverse_view_projection * glm::vec4{ndc_x, ndc_y, 1.0f, 1.0f};
            if (!IsFinite(near_clip) || !IsFinite(far_clip) ||
                std::abs(near_clip.w) <= 1.0e-8f ||
                std::abs(far_clip.w) <= 1.0e-8f) {
                return false;
            }

            const glm::vec3 near_point =
                glm::vec3{near_clip} / near_clip.w;
            const glm::vec3 far_point = glm::vec3{far_clip} / far_clip.w;
            const glm::vec3 direction = far_point - near_point;
            const float length_squared = glm::dot(direction, direction);
            if (!IsFinite(near_point) || !IsFinite(far_point) ||
                !IsFinite(length_squared) || length_squared <= 1.0e-12f) {
                return false;
            }

            ray = {near_point, direction / std::sqrt(length_squared)};
            return true;
        }

        inline bool IntersectPlane(
            const ViewportRay& ray, const glm::vec3& plane_point,
            const glm::vec3& plane_normal, glm::vec3& hit_point)
        {
            if (!IsFinite(ray.origin) || !IsFinite(ray.direction) ||
                !IsFinite(plane_point) || !IsFinite(plane_normal)) {
                return false;
            }
            const float normal_length_squared =
                glm::dot(plane_normal, plane_normal);
            const float denominator = glm::dot(ray.direction, plane_normal);
            if (!IsFinite(normal_length_squared) ||
                normal_length_squared <= 1.0e-12f ||
                !IsFinite(denominator) || std::abs(denominator) <= 1.0e-7f) {
                return false;
            }

            const float distance =
                glm::dot(plane_point - ray.origin, plane_normal) /
                denominator;
            if (!IsFinite(distance) || distance < 0.0f) {
                return false;
            }
            hit_point = ray.origin + ray.direction * distance;
            return IsFinite(hit_point);
        }

        inline bool TransformRayToLocal(
            const ViewportRay& ray, const glm::mat4& world_transform,
            glm::vec3& local_origin, glm::vec3& local_direction)
        {
            if (!IsFinite(ray.origin) || !IsFinite(ray.direction) ||
                !IsFinite(world_transform)) {
                return false;
            }
            const float direction_length_squared =
                glm::dot(ray.direction, ray.direction);
            if (!IsFinite(direction_length_squared) ||
                direction_length_squared <= 1.0e-12f) {
                return false;
            }
            const float determinant = glm::determinant(world_transform);
            if (!IsFinite(determinant) || std::abs(determinant) <= 1.0e-8f) {
                return false;
            }
            const glm::mat4 inverse_transform = glm::inverse(world_transform);
            if (!IsFinite(inverse_transform)) {
                return false;
            }
            const glm::vec4 origin =
                inverse_transform * glm::vec4{ray.origin, 1.0f};
            const glm::vec4 direction =
                inverse_transform * glm::vec4{ray.direction, 0.0f};
            if (!IsFinite(origin) || !IsFinite(direction) ||
                std::abs(origin.w) <= 1.0e-8f) {
                return false;
            }
            local_origin = glm::vec3{origin} / origin.w;
            local_direction = glm::vec3{direction};
            return IsFinite(local_origin) && IsFinite(local_direction);
        }

        inline bool IntersectBounds(
            const ViewportRay& ray, const glm::mat4& world_transform,
            const ViewportBounds& bounds, float& distance)
        {
            if (!IsValidBounds(bounds)) {
                return false;
            }
            glm::vec3 origin;
            glm::vec3 direction;
            if (!TransformRayToLocal(
                    ray, world_transform, origin, direction)) {
                return false;
            }

            float near_distance = 0.0f;
            float far_distance = std::numeric_limits<float>::infinity();
            for (glm::length_t axis = 0; axis < 3; ++axis) {
                if (std::abs(direction[axis]) <= 1.0e-8f) {
                    if (origin[axis] < bounds.minimum[axis] ||
                        origin[axis] > bounds.maximum[axis]) {
                        return false;
                    }
                    continue;
                }
                float first =
                    (bounds.minimum[axis] - origin[axis]) / direction[axis];
                float second =
                    (bounds.maximum[axis] - origin[axis]) / direction[axis];
                if (first > second) {
                    std::swap(first, second);
                }
                near_distance = std::max(near_distance, first);
                far_distance = std::min(far_distance, second);
                if (near_distance > far_distance) {
                    return false;
                }
            }
            if (!IsFinite(near_distance)) {
                return false;
            }
            distance = near_distance;
            return true;
        }

        inline bool Intersect2DBounds(
            const ViewportRay& ray, const glm::mat4& world_transform,
            const ViewportBounds& bounds, float& distance)
        {
            if (!IsValidBounds(bounds)) {
                return false;
            }
            glm::vec3 origin;
            glm::vec3 direction;
            if (!TransformRayToLocal(
                    ray, world_transform, origin, direction) ||
                std::abs(direction.z) <= 1.0e-8f) {
                return false;
            }
            const float hit_distance = -origin.z / direction.z;
            if (!IsFinite(hit_distance) || hit_distance < 0.0f) {
                return false;
            }
            const glm::vec3 point = origin + direction * hit_distance;
            if (!IsFinite(point) || point.x < bounds.minimum.x ||
                point.x > bounds.maximum.x || point.y < bounds.minimum.y ||
                point.y > bounds.maximum.y) {
                return false;
            }
            distance = hit_distance;
            return true;
        }

        inline std::optional<std::size_t> PickNearest3D(
            const ViewportRay& ray,
            std::span<const ViewportPickTarget> targets)
        {
            std::optional<std::size_t> selected;
            float closest_distance = std::numeric_limits<float>::infinity();
            for (std::size_t index = 0; index < targets.size(); ++index) {
                const auto& target = targets[index];
                float distance = 0.0f;
                if (target.visible &&
                    IntersectBounds(
                        ray, target.world_transform, target.local_bounds,
                        distance) &&
                    distance < closest_distance) {
                    selected = index;
                    closest_distance = distance;
                }
            }
            return selected;
        }

        inline std::optional<std::size_t> PickTopmost2D(
            const ViewportRay& ray,
            std::span<const ViewportPickTarget> targets)
        {
            std::optional<std::size_t> selected;
            std::int32_t top_layer = std::numeric_limits<std::int32_t>::min();
            for (std::size_t index = 0; index < targets.size(); ++index) {
                const auto& target = targets[index];
                float distance = 0.0f;
                if (target.visible && target.layer >= top_layer &&
                    Intersect2DBounds(
                        ray, target.world_transform, target.local_bounds,
                        distance)) {
                    selected = index;
                    top_layer = target.layer;
                }
            }
            return selected;
        }

        inline glm::vec3 SnapPosition(
            glm::vec3 position, float step, bool two_dimensional)
        {
            if (!IsFinite(position) || !IsFinite(step) || step <= 0.0f) {
                return position;
            }
            position.x = std::round(position.x / step) * step;
            position.y = std::round(position.y / step) * step;
            if (!two_dimensional) {
                position.z = std::round(position.z / step) * step;
            }
            return position;
        }

    } // namespace ViewportMath

} // namespace Stratium::Editor::Detail
