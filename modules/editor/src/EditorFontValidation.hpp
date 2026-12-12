#pragma once

#include <cstddef>
#include <span>
#include <string>

namespace Stratium::Editor::Detail {

    bool ValidateEditorFont(
        std::span<const std::byte> font_data, std::string& error);

} // namespace Stratium::Editor::Detail
