#include "SpriteSheetMetadata.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

} // namespace

int main()
{
    Stratium::Graphics::SpriteSheet sheet;
    std::string error;
    Check(
        Stratium::Editor::Detail::ParseSpriteSheetMetadata(
            "sprites/player.png",
            R"({
                "format": "stratium.sprite_sheet",
                "version": 1,
                "columns": 4,
                "rows": 2,
                "frame_count": 7,
                "start_frame": 2,
                "frames_per_second": 12,
                "autoplay": true,
                "loop": true,
                "ping_pong": false
            })",
            sheet, error),
        "valid Sprite Sheet metadata should parse");
    Check(
        sheet.metadata_asset_id ==
            "sprites/player.png.sprites.json" &&
            sheet.columns == 4 && sheet.rows == 2 &&
            sheet.frame_count == 7 && sheet.current_frame == 2 &&
            sheet.frames_per_second == 12.0f && sheet.playing &&
            sheet.loop && !sheet.ping_pong,
        "Sprite Sheet metadata should map to runtime state");

    Check(
        !Stratium::Editor::Detail::ParseSpriteSheetMetadata(
            "sprites/player.png",
            R"({"format":"stratium.sprite_sheet","version":1,
                "columns":4,"rows":1,"frame_count":5})",
            sheet, error) &&
            error.find("frame settings") != std::string::npos,
        "Sprite Sheet frame count must fit the grid");
    Check(
        !Stratium::Editor::Detail::ParseSpriteSheetMetadata(
            "sprites/player.png", "{broken", sheet, error) &&
            !error.empty(),
        "malformed Sprite Sheet metadata should report an error");

    std::cout << "Sprite Sheet metadata tests passed.\n";
    return EXIT_SUCCESS;
}
