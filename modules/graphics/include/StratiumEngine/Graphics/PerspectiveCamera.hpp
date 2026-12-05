#pragma once

#include <glm/glm.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdint>

namespace Stratium::Graphics {

    struct PerspectiveCamera {
        float vertical_fov_radians = 0.7853981634f;
        float near_plane = 0.1f;
        float far_plane = 1000.0f;

        bool BuildViewProjection(
            const glm::vec3& position,
            const glm::quat& rotation,
            std::uint32_t viewport_width,
            std::uint32_t viewport_height,
            glm::mat4& view_projection) const noexcept
        {
            const float rotation_length = glm::dot(rotation, rotation);
            if (viewport_width == 0 || viewport_height == 0 ||
                !std::isfinite(vertical_fov_radians) ||
                vertical_fov_radians <= 0.0f ||
                vertical_fov_radians >= 3.14159265358979323846f ||
                !std::isfinite(near_plane) || near_plane <= 0.0f ||
                !std::isfinite(far_plane) || far_plane <= near_plane ||
                !std::isfinite(position.x) || !std::isfinite(position.y) ||
                !std::isfinite(position.z) || !std::isfinite(rotation_length) ||
                rotation_length <= 1.0e-12f) {
                return false;
            }

            const glm::quat normalized_rotation = glm::normalize(rotation);
            const glm::vec3 vector_part{
                normalized_rotation.x, normalized_rotation.y, normalized_rotation.z};
            const auto rotate = [&](const glm::vec3& vector) {
                return vector + 2.0f * glm::cross(
                    vector_part,
                    glm::cross(vector_part, vector) + normalized_rotation.w * vector);
            };
            const glm::vec3 forward = rotate({0.0f, 0.0f, -1.0f});
            const glm::vec3 up = rotate({0.0f, 1.0f, 0.0f});
            const glm::mat4 view = glm::lookAtRH(position, position + forward, up);
            const float aspect = static_cast<float>(viewport_width) /
                                 static_cast<float>(viewport_height);
            const glm::mat4 projection = glm::perspectiveRH_ZO(
                vertical_fov_radians, aspect, near_plane, far_plane);
            view_projection = projection * view;
            return true;
        }
    };

} // namespace Stratium::Graphics
