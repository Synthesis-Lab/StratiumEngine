#include "StratiumEngine/Graphics/SpriteSheet.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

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
    sheet.columns = 4;
    sheet.rows = 2;
    sheet.frame_count = 7;
    sheet.current_frame = 0;
    sheet.frames_per_second = 10.0f;
    sheet.playing = true;
    sheet.loop = true;

    sheet.Advance(0.35f);
    Check(sheet.current_frame == 3, "sprite animation should advance by elapsed frames");
    sheet.Advance(0.4f);
    Check(sheet.current_frame == 0, "looped sprite animation should wrap");

    sheet.current_frame = 6;
    sheet.loop = false;
    sheet.Advance(0.1f);
    Check(
        sheet.current_frame == 6 && !sheet.playing,
        "one-shot animation should stop on the last frame");

    sheet.current_frame = 0;
    sheet.playing = true;
    sheet.ping_pong = true;
    sheet.loop = false;
    sheet.Advance(0.8f);
    Check(
        sheet.current_frame == 5 && sheet.reverse,
        "ping-pong animation should reverse at the last frame");

    const auto region = sheet.GetTextureRegion();
    Check(
        std::abs(region.x - 0.25f) < 0.0001f &&
            std::abs(region.y - 0.5f) < 0.0001f &&
            std::abs(region.z - 0.25f) < 0.0001f &&
            std::abs(region.w - 0.5f) < 0.0001f,
        "sprite frame should map to the expected texture region");

    std::cout << "Sprite Sheet tests passed.\n";
    return EXIT_SUCCESS;
}
