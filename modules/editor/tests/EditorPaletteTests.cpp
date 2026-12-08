#include "EditorPalette.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

    using Stratium::Editor::Detail::EditorPalette;
    using Stratium::Editor::Detail::GetEditorPalette;
    using Stratium::Editor::Detail::SrgbChannelToUnit;
    using Stratium::Editor::Detail::SrgbColor;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    float ToLinear(float srgb)
    {
        return srgb <= 0.04045f
            ? srgb / 12.92f
            : std::pow((srgb + 0.055f) / 1.055f, 2.4f);
    }

    float Luminance(const SrgbColor& color)
    {
        return 0.2126f * ToLinear(SrgbChannelToUnit(color.red)) +
               0.7152f * ToLinear(SrgbChannelToUnit(color.green)) +
               0.0722f * ToLinear(SrgbChannelToUnit(color.blue));
    }

    float ContrastRatio(const SrgbColor& first, const SrgbColor& second)
    {
        const float first_luminance = Luminance(first);
        const float second_luminance = Luminance(second);
        return (std::max(first_luminance, second_luminance) + 0.05f) /
               (std::min(first_luminance, second_luminance) + 0.05f);
    }

    void CheckThemeContrast(const EditorPalette& palette)
    {
        Check(ContrastRatio(palette.text, palette.window_background) >= 4.5f,
            "primary text should meet WCAG AA contrast on the window background");
        Check(ContrastRatio(palette.text, palette.panel_background) >= 4.5f,
            "primary text should meet WCAG AA contrast on panel backgrounds");
        Check(ContrastRatio(palette.text, palette.popup_background) >= 4.5f,
            "primary text should meet WCAG AA contrast on popup backgrounds");
        Check(ContrastRatio(palette.text_disabled, palette.window_background) >= 3.0f,
            "disabled text should remain readable");
        Check(ContrastRatio(palette.text, palette.button) >= 4.5f &&
                  ContrastRatio(palette.text, palette.button_hovered) >= 4.5f &&
                  ContrastRatio(palette.text, palette.button_active) >= 4.5f,
            "button states should preserve readable text contrast");
        Check(ContrastRatio(palette.text, palette.header) >= 4.5f &&
                  ContrastRatio(palette.text, palette.header_hovered) >= 4.5f &&
                  ContrastRatio(palette.text, palette.header_active) >= 4.5f,
            "selection and hover headers should preserve readable text contrast");
        Check(ContrastRatio(palette.accent, palette.window_background) >= 4.5f,
            "accent text should remain readable on the window background");
        Check(ContrastRatio(palette.success, palette.window_background) >= 4.5f,
            "success status should remain readable");
        Check(ContrastRatio(palette.warning, palette.window_background) >= 4.5f,
            "warning status should remain readable");
        Check(ContrastRatio(palette.error, palette.window_background) >= 4.5f,
            "error status should remain readable");
    }

    void TestAuthoredColorsAreSrgbBytes()
    {
        const auto& palette = GetEditorPalette(true);
        Check(palette.window_background.red == 230 &&
                  palette.window_background.green == 236 &&
                  palette.window_background.blue == 243,
            "palette channels should be authored as 8-bit sRGB values");
        Check(std::abs(SrgbChannelToUnit(128) - 128.0f / 255.0f) < 1.0e-6f,
            "ImGui channel normalization should preserve sRGB code values");
    }

} // namespace

int main()
{
    TestAuthoredColorsAreSrgbBytes();
    CheckThemeContrast(GetEditorPalette(false));
    CheckThemeContrast(GetEditorPalette(true));
    std::cout << "Editor palette tests passed.\n";
    return EXIT_SUCCESS;
}
