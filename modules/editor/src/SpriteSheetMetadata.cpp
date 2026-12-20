#include "SpriteSheetMetadata.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <limits>

namespace Stratium::Editor::Detail {

    bool ParseSpriteSheetMetadata(
        std::string_view texture_asset_path, std::string_view contents,
        Graphics::SpriteSheet& sheet, std::string& error)
    {
        using Json = nlohmann::json;
        try {
            const auto document = Json::parse(contents);
            if (document.value("format", "") != "stratium.sprite_sheet" ||
                document.value("version", 0) != 1) {
                error =
                    "Sprite Sheet metadata has an unsupported format or version.";
                return false;
            }
            const auto columns = document.value("columns", 0);
            const auto rows = document.value("rows", 0);
            const auto default_frame_count =
                static_cast<std::uint64_t>(columns) *
                static_cast<std::uint64_t>(rows);
            const auto frame_count =
                document.value<std::uint64_t>(
                    "frame_count", default_frame_count);
            const auto current_frame =
                document.value<std::uint64_t>("start_frame", 0);
            const auto frames_per_second =
                document.value("frames_per_second", 0.0);
            if (columns <= 0 || rows <= 0 || frame_count == 0 ||
                frame_count > default_frame_count ||
                frame_count >
                    std::numeric_limits<std::uint32_t>::max() ||
                current_frame >= frame_count ||
                !std::isfinite(frames_per_second) ||
                frames_per_second < 0.0) {
                error =
                    "Sprite Sheet metadata contains invalid frame settings.";
                return false;
            }
            if (static_cast<std::uint64_t>(columns) >
                    std::numeric_limits<std::uint32_t>::max() ||
                static_cast<std::uint64_t>(rows) >
                    std::numeric_limits<std::uint32_t>::max()) {
                error = "Sprite Sheet dimensions exceed the supported range.";
                return false;
            }

            std::string metadata_path{texture_asset_path};
            metadata_path += ".sprites.json";
            sheet = {};
            sheet.metadata_asset_id = std::move(metadata_path);
            sheet.columns = static_cast<std::uint32_t>(columns);
            sheet.rows = static_cast<std::uint32_t>(rows);
            sheet.frame_count = static_cast<std::uint32_t>(frame_count);
            sheet.current_frame =
                static_cast<std::uint32_t>(current_frame);
            sheet.frames_per_second =
                static_cast<float>(frames_per_second);
            sheet.playing = document.value("autoplay", true) &&
                            sheet.frames_per_second > 0.0f;
            sheet.loop = document.value("loop", true);
            sheet.ping_pong = document.value("ping_pong", false);
            error.clear();
            return true;
        } catch (const Json::exception& exception) {
            error = "Could not parse Sprite Sheet metadata: " +
                    std::string{exception.what()};
            return false;
        }
    }

} // namespace Stratium::Editor::Detail
