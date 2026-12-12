#pragma once

#include <cstdint>

namespace Stratium::Editor::Detail {

    struct SrgbColor {
        std::uint8_t red;
        std::uint8_t green;
        std::uint8_t blue;
        std::uint8_t alpha = 255;
    };

    struct EditorPalette {
        SrgbColor window_background;
        SrgbColor panel_background;
        SrgbColor popup_background;
        SrgbColor border;
        SrgbColor text;
        SrgbColor text_disabled;
        SrgbColor frame;
        SrgbColor frame_hovered;
        SrgbColor frame_active;
        SrgbColor title_bar;
        SrgbColor title_bar_active;
        SrgbColor menu_bar;
        SrgbColor scrollbar_background;
        SrgbColor scrollbar_grab;
        SrgbColor scrollbar_grab_hovered;
        SrgbColor scrollbar_grab_active;
        SrgbColor accent;
        SrgbColor accent_hovered;
        SrgbColor accent_active;
        SrgbColor button;
        SrgbColor button_hovered;
        SrgbColor button_active;
        SrgbColor header;
        SrgbColor header_hovered;
        SrgbColor header_active;
        SrgbColor tab;
        SrgbColor tab_hovered;
        SrgbColor tab_active;
        SrgbColor tab_unfocused;
        SrgbColor tab_unfocused_active;
        SrgbColor separator;
        SrgbColor separator_hovered;
        SrgbColor separator_active;
        SrgbColor selection;
        SrgbColor docking_preview;
        SrgbColor drag_drop;
        SrgbColor table_header;
        SrgbColor success;
        SrgbColor warning;
        SrgbColor error;
    };

    inline constexpr EditorPalette DarkEditorPalette{
        .window_background = {23, 27, 36},
        .panel_background = {29, 35, 46},
        .popup_background = {36, 44, 57, 250},
        .border = {59, 70, 86, 220},
        .text = {233, 238, 245},
        .text_disabled = {144, 156, 175},
        .frame = {37, 45, 58},
        .frame_hovered = {48, 61, 79},
        .frame_active = {58, 75, 97},
        .title_bar = {20, 24, 32},
        .title_bar_active = {26, 38, 52},
        .menu_bar = {29, 35, 46},
        .scrollbar_background = {20, 24, 32},
        .scrollbar_grab = {59, 70, 86},
        .scrollbar_grab_hovered = {83, 99, 123},
        .scrollbar_grab_active = {105, 128, 157},
        .accent = {121, 196, 232},
        .accent_hovered = {151, 212, 240},
        .accent_active = {92, 178, 222},
        .button = {43, 87, 120},
        .button_hovered = {53, 106, 145},
        .button_active = {36, 74, 103},
        .header = {38, 60, 82},
        .header_hovered = {44, 78, 108},
        .header_active = {53, 94, 127},
        .tab = {35, 42, 53},
        .tab_hovered = {58, 79, 103},
        .tab_active = {29, 43, 59},
        .tab_unfocused = {31, 37, 47},
        .tab_unfocused_active = {39, 50, 64},
        .separator = {59, 70, 86, 220},
        .separator_hovered = {92, 178, 222},
        .separator_active = {121, 196, 232},
        .selection = {58, 102, 140, 180},
        .docking_preview = {121, 196, 232, 150},
        .drag_drop = {131, 207, 241},
        .table_header = {38, 48, 63},
        .success = {119, 215, 160},
        .warning = {241, 195, 110},
        .error = {255, 138, 138}};

    inline constexpr EditorPalette LightEditorPalette{
        .window_background = {230, 236, 243},
        .panel_background = {243, 246, 250},
        .popup_background = {252, 253, 254},
        .border = {190, 202, 217},
        .text = {32, 43, 58},
        .text_disabled = {104, 119, 140},
        .frame = {225, 233, 242},
        .frame_hovered = {211, 226, 241},
        .frame_active = {196, 216, 236},
        .title_bar = {216, 226, 238},
        .title_bar_active = {202, 220, 239},
        .menu_bar = {222, 231, 241},
        .scrollbar_background = {225, 231, 238},
        .scrollbar_grab = {174, 189, 207},
        .scrollbar_grab_hovered = {143, 164, 188},
        .scrollbar_grab_active = {119, 144, 173},
        .accent = {29, 105, 154},
        .accent_hovered = {24, 87, 132},
        .accent_active = {20, 72, 110},
        .button = {209, 227, 242},
        .button_hovered = {190, 217, 239},
        .button_active = {169, 204, 233},
        .header = {220, 234, 246},
        .header_hovered = {196, 221, 242},
        .header_active = {180, 211, 238},
        .tab = {218, 228, 239},
        .tab_hovered = {190, 215, 237},
        .tab_active = {248, 250, 253},
        .tab_unfocused = {226, 233, 241},
        .tab_unfocused_active = {237, 243, 249},
        .separator = {190, 202, 217},
        .separator_hovered = {29, 105, 154},
        .separator_active = {24, 87, 132},
        .selection = {91, 151, 201, 88},
        .docking_preview = {29, 105, 154, 112},
        .drag_drop = {24, 87, 132},
        .table_header = {221, 231, 241},
        .success = {23, 107, 64},
        .warning = {128, 86, 0},
        .error = {180, 35, 45}};

    inline constexpr SrgbColor GizmoAxisX{239, 82, 82, 245};
    inline constexpr SrgbColor GizmoAxisY{95, 220, 125, 245};
    inline constexpr SrgbColor GizmoAxisZ{90, 150, 245, 245};
    inline constexpr SrgbColor GizmoRotate{232, 190, 80, 230};
    inline constexpr SrgbColor GizmoCenter{245, 245, 245, 240};

    constexpr float SrgbChannelToUnit(std::uint8_t channel)
    {
        return static_cast<float>(channel) / 255.0f;
    }

    constexpr const EditorPalette& GetEditorPalette(bool light)
    {
        return light ? LightEditorPalette : DarkEditorPalette;
    }

    void apply_editor_theme(bool light, float scale = 1.0f);

} // namespace Stratium::Editor::Detail
