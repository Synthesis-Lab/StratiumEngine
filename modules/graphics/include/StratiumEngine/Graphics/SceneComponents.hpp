#pragma once

#include <glm/vec3.hpp>

namespace Stratium::Graphics {

    struct camera_component {
        bool primary = true;
        float orthographic_height = 720.0f;
        float vertical_fov_radians = 0.7853981634f;
        float near_plane = 0.1f;
        float far_plane = 1000.0f;
    };

    enum class light_type {
        directional,
        point
    };

    struct light_component {
        light_type type = light_type::directional;
        glm::vec3 color{1.0f};
        float intensity = 1.0f;
        bool enabled = true;
    };

} // namespace Stratium::Graphics
