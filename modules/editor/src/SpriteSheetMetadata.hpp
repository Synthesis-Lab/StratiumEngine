#pragma once

#include "StratiumEngine/Graphics/SpriteSheet.hpp"

#include <string>
#include <string_view>

namespace Stratium::Editor::Detail {

    bool ParseSpriteSheetMetadata(
        std::string_view texture_asset_path, std::string_view contents,
        Graphics::SpriteSheet& sheet, std::string& error);

} // namespace Stratium::Editor::Detail
