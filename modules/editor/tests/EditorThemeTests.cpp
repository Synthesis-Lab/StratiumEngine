#include "EditorPalette.hpp"

#include "imgui.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

    void check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

} // namespace

int main()
{
    ImGui::CreateContext();
    auto& style = ImGui::GetStyle();
    Stratium::Editor::Detail::apply_editor_theme(false, 0.75f);
    const float minimum_scale_padding = style.WindowBorderHoverPadding;
    check(minimum_scale_padding > 0.0f,
          "minimum supported UI scale must preserve resizable window borders");

    for (int iteration = 0; iteration < 20; ++iteration) {
        Stratium::Editor::Detail::apply_editor_theme(
            iteration % 2 != 0, iteration % 2 == 0 ? 0.75f : 1.5f);
        check(style.WindowBorderHoverPadding > 0.0f,
              "reapplying themes and scale must not collapse border padding");
    }
    Stratium::Editor::Detail::apply_editor_theme(false, 0.75f);
    check(std::abs(style.WindowBorderHoverPadding - minimum_scale_padding) <
              0.001f &&
              std::abs(style.FontScaleMain - 0.75f) < 0.001f,
          "reapplying a scale must always derive from the unscaled style");

    ImGui::DestroyContext();
    std::cout << "Editor theme scale tests passed.\n";
    return EXIT_SUCCESS;
}
