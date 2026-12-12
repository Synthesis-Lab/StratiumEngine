#include "EditorPalette.hpp"

#include "imgui.h"

#include <algorithm>

namespace Stratium::Editor::Detail {
    namespace {

        ImVec4 to_imgui_color(SrgbColor color)
        {
            return {
                SrgbChannelToUnit(color.red),
                SrgbChannelToUnit(color.green),
                SrgbChannelToUnit(color.blue),
                SrgbChannelToUnit(color.alpha)};
        }

    } // namespace

    void apply_editor_theme(bool light, float scale)
    {
        auto& style = ImGui::GetStyle();
        style = ImGuiStyle{};
        if (light) {
            ImGui::StyleColorsLight();
        } else {
            ImGui::StyleColorsDark();
        }
        style.WindowRounding = 7.0f;
        style.ChildRounding = 5.0f;
        style.FrameRounding = 4.0f;
        style.PopupRounding = 5.0f;
        style.ScrollbarRounding = 6.0f;
        style.GrabRounding = 4.0f;
        style.WindowPadding = {10.0f, 9.0f};
        style.FramePadding = {8.0f, 5.0f};
        style.ItemSpacing = {8.0f, 6.0f};
        style.WindowBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.PopupBorderSize = 1.0f;
        style.DockingSeparatorSize = 2.0f;

        const auto& palette = GetEditorPalette(light);
        auto set_color = [&](ImGuiCol index, SrgbColor color) {
            style.Colors[index] = to_imgui_color(color);
        };
        set_color(ImGuiCol_Text, palette.text);
        set_color(ImGuiCol_TextDisabled, palette.text_disabled);
        set_color(ImGuiCol_WindowBg, palette.window_background);
        set_color(ImGuiCol_ChildBg, palette.panel_background);
        set_color(ImGuiCol_PopupBg, palette.popup_background);
        set_color(ImGuiCol_Border, palette.border);
        set_color(ImGuiCol_BorderShadow, {0, 0, 0, 0});
        set_color(ImGuiCol_FrameBg, palette.frame);
        set_color(ImGuiCol_FrameBgHovered, palette.frame_hovered);
        set_color(ImGuiCol_FrameBgActive, palette.frame_active);
        set_color(ImGuiCol_TitleBg, palette.title_bar);
        set_color(ImGuiCol_TitleBgActive, palette.title_bar_active);
        set_color(ImGuiCol_TitleBgCollapsed, palette.title_bar);
        set_color(ImGuiCol_MenuBarBg, palette.menu_bar);
        set_color(ImGuiCol_ScrollbarBg, palette.scrollbar_background);
        set_color(ImGuiCol_ScrollbarGrab, palette.scrollbar_grab);
        set_color(ImGuiCol_ScrollbarGrabHovered, palette.scrollbar_grab_hovered);
        set_color(ImGuiCol_ScrollbarGrabActive, palette.scrollbar_grab_active);
        set_color(ImGuiCol_CheckMark, palette.accent);
        set_color(ImGuiCol_SliderGrab, palette.accent);
        set_color(ImGuiCol_SliderGrabActive, palette.accent_active);
        set_color(ImGuiCol_Button, palette.button);
        set_color(ImGuiCol_ButtonHovered, palette.button_hovered);
        set_color(ImGuiCol_ButtonActive, palette.button_active);
        set_color(ImGuiCol_Header, palette.header);
        set_color(ImGuiCol_HeaderHovered, palette.header_hovered);
        set_color(ImGuiCol_HeaderActive, palette.header_active);
        set_color(ImGuiCol_Separator, palette.separator);
        set_color(ImGuiCol_SeparatorHovered, palette.separator_hovered);
        set_color(ImGuiCol_SeparatorActive, palette.separator_active);
        set_color(ImGuiCol_ResizeGrip, palette.header);
        set_color(ImGuiCol_ResizeGripHovered, palette.accent_hovered);
        set_color(ImGuiCol_ResizeGripActive, palette.accent_active);
        set_color(ImGuiCol_InputTextCursor, palette.accent);
        set_color(ImGuiCol_Tab, palette.tab);
        set_color(ImGuiCol_TabHovered, palette.tab_hovered);
        set_color(ImGuiCol_TabSelected, palette.tab_active);
        set_color(ImGuiCol_TabSelectedOverline, palette.accent);
        set_color(ImGuiCol_TabDimmed, palette.tab_unfocused);
        set_color(ImGuiCol_TabDimmedSelected, palette.tab_unfocused_active);
        set_color(ImGuiCol_TabDimmedSelectedOverline, palette.accent);
        set_color(ImGuiCol_DockingPreview, palette.docking_preview);
        set_color(ImGuiCol_DockingEmptyBg, palette.panel_background);
        set_color(ImGuiCol_PlotLines, palette.accent);
        set_color(ImGuiCol_PlotLinesHovered, palette.accent_hovered);
        set_color(ImGuiCol_PlotHistogram, palette.warning);
        set_color(ImGuiCol_PlotHistogramHovered, palette.error);
        set_color(ImGuiCol_TableHeaderBg, palette.table_header);
        set_color(ImGuiCol_TableBorderStrong, palette.border);
        set_color(ImGuiCol_TableBorderLight, palette.separator);
        set_color(ImGuiCol_TableRowBg, palette.panel_background);
        set_color(
            ImGuiCol_TableRowBgAlt,
            light ? palette.window_background : palette.popup_background);
        set_color(ImGuiCol_TextLink, palette.accent);
        set_color(ImGuiCol_TextSelectedBg, palette.selection);
        set_color(ImGuiCol_TreeLines, palette.border);
        set_color(ImGuiCol_DragDropTarget, palette.drag_drop);
        set_color(ImGuiCol_DragDropTargetBg, palette.selection);
        set_color(ImGuiCol_UnsavedMarker, palette.warning);
        set_color(ImGuiCol_NavCursor, palette.accent);
        set_color(ImGuiCol_NavWindowingHighlight, palette.accent);
        set_color(
            ImGuiCol_NavWindowingDimBg,
            light ? SrgbColor{32, 43, 58, 64} : SrgbColor{0, 0, 0, 96});
        set_color(
            ImGuiCol_ModalWindowDimBg,
            light ? SrgbColor{32, 43, 58, 96} : SrgbColor{0, 0, 0, 128});

        const float safe_scale = std::clamp(scale, 0.75f, 1.5f);
        style.ScaleAllSizes(safe_scale);
        style.FontScaleMain = safe_scale;
    }

} // namespace Stratium::Editor::Detail
