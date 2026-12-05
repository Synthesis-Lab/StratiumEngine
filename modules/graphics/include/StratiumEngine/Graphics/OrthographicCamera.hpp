#pragma once

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstdint>

namespace Stratium::Graphics {

    struct OrthographicCamera {
        float left = 0.0f;
        float right = 1280.0f;
        float top = 0.0f;
        float bottom = 720.0f;
        float near_plane = -1000.0f;
        float far_plane = 1000.0f;
        glm::vec3 position{0.0f};

        bool BuildViewProjection(
            std::uint32_t viewport_width,
            std::uint32_t viewport_height,
            glm::mat4& view_projection) const noexcept
        {
            if (viewport_width == 0 || viewport_height == 0 ||
                !std::isfinite(left) || !std::isfinite(right) ||
                !std::isfinite(top) || !std::isfinite(bottom) ||
                !std::isfinite(near_plane) || !std::isfinite(far_plane) ||
                !std::isfinite(position.x) || !std::isfinite(position.y) ||
                !std::isfinite(position.z) || right <= left || bottom <= top ||
                far_plane <= near_plane) {
                return false;
            }

            const float viewport_aspect =
                static_cast<float>(viewport_width) / static_cast<float>(viewport_height);
            const float camera_aspect = (right - left) / (bottom - top);
            const float center_x = (left + right) * 0.5f;
            const float center_y = (top + bottom) * 0.5f;
            float half_width = (right - left) * 0.5f;
            float half_height = (bottom - top) * 0.5f;
            if (viewport_aspect > camera_aspect) {
                half_width = half_height * viewport_aspect;
            } else {
                half_height = half_width / viewport_aspect;
            }

            const glm::mat4 view = glm::translate(glm::mat4{1.0f}, -position);
            const glm::mat4 projection = glm::ortho(
                center_x - half_width,
                center_x + half_width,
                center_y + half_height,
                center_y - half_height,
                near_plane,
                far_plane);
            view_projection = projection * view;
            return true;
        }
    };

} // namespace Stratium::Graphics
