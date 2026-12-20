#pragma once

#include <cmath>
#include <cstdint>
#include <glm/vec4.hpp>
#include <string>

namespace Stratium::Graphics {

    struct SpriteSheet {
        std::string metadata_asset_id;
        std::uint32_t columns = 1;
        std::uint32_t rows = 1;
        std::uint32_t frame_count = 1;
        std::uint32_t current_frame = 0;
        float frames_per_second = 0.0f;
        float elapsed_seconds = 0.0f;
        bool playing = false;
        bool loop = true;
        bool ping_pong = false;
        bool reverse = false;

        glm::vec4 GetTextureRegion() const noexcept
        {
            if (columns == 0 || rows == 0 || frame_count == 0) {
                return {0.0f, 0.0f, 1.0f, 1.0f};
            }
            const auto frame = current_frame % frame_count;
            const float frame_width = 1.0f / static_cast<float>(columns);
            const float frame_height = 1.0f / static_cast<float>(rows);
            return {
                static_cast<float>(frame % columns) * frame_width,
                static_cast<float>(frame / columns) * frame_height,
                frame_width,
                frame_height};
        }

        void Advance(float delta_seconds) noexcept
        {
            if (!playing || frame_count <= 1 ||
                !std::isfinite(frames_per_second) ||
                frames_per_second <= 0.0f ||
                !std::isfinite(delta_seconds) || delta_seconds < 0.0f) {
                return;
            }
            elapsed_seconds += delta_seconds;
            const float frame_duration = 1.0f / frames_per_second;
            while (elapsed_seconds >= frame_duration) {
                elapsed_seconds -= frame_duration;
                if (ping_pong) {
                    if (!reverse && current_frame + 1 >= frame_count) {
                        reverse = true;
                    } else if (reverse && current_frame == 0) {
                        reverse = false;
                    }
                    current_frame = reverse
                        ? current_frame - 1
                        : current_frame + 1;
                } else if (current_frame + 1 < frame_count) {
                    ++current_frame;
                } else if (loop) {
                    current_frame = 0;
                } else {
                    playing = false;
                    elapsed_seconds = 0.0f;
                    break;
                }
            }
            current_frame %= frame_count;
        }
    };

} // namespace Stratium::Graphics
