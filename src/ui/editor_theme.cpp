#include "editor_theme.h"

#include "compiled/warning_off.h"
#include <array>
#include <filesystem>
#include <imgui.h>
#include "compiled/warning_on.h"

namespace editor
{
void ApplyEditorTheme()
{
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.PopupRounding = 4.0f;
    style.TabRounding = 3.0f;
    style.ScrollbarRounding = 6.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.ItemSpacing = ImVec2(8.0f, 5.0f);
    style.FramePadding = ImVec2(6.0f, 3.0f);
    style.IndentSpacing = 14.0f;
    style.WindowMenuButtonPosition = ImGuiDir_None;

    ImVec4 *colors = style.Colors;
    const ImVec4 background{0.11f, 0.11f, 0.12f, 1.0f};
    const ImVec4 panel{0.14f, 0.14f, 0.16f, 1.0f};
    const ImVec4 frame{0.19f, 0.20f, 0.22f, 1.0f};
    const ImVec4 frame_hovered{0.25f, 0.27f, 0.30f, 1.0f};
    const ImVec4 accent{0.26f, 0.52f, 0.86f, 1.0f};
    const ImVec4 accent_soft{0.26f, 0.52f, 0.86f, 0.45f};

    colors[ImGuiCol_WindowBg] = panel;
    colors[ImGuiCol_ChildBg] = panel;
    colors[ImGuiCol_PopupBg] = ImVec4{0.12f, 0.12f, 0.14f, 0.98f};
    colors[ImGuiCol_MenuBarBg] = background;
    colors[ImGuiCol_TitleBg] = background;
    colors[ImGuiCol_TitleBgActive] = background;
    colors[ImGuiCol_DockingEmptyBg] = background;
    colors[ImGuiCol_FrameBg] = frame;
    colors[ImGuiCol_FrameBgHovered] = frame_hovered;
    colors[ImGuiCol_FrameBgActive] = frame_hovered;
    colors[ImGuiCol_Header] = accent_soft;
    colors[ImGuiCol_HeaderHovered] = ImVec4{0.26f, 0.52f, 0.86f, 0.60f};
    colors[ImGuiCol_HeaderActive] = accent;
    colors[ImGuiCol_Button] = frame;
    colors[ImGuiCol_ButtonHovered] = frame_hovered;
    colors[ImGuiCol_ButtonActive] = accent;
    colors[ImGuiCol_CheckMark] = accent;
    colors[ImGuiCol_SliderGrab] = accent;
    colors[ImGuiCol_SliderGrabActive] = accent;
    colors[ImGuiCol_Tab] = background;
    colors[ImGuiCol_TabHovered] = frame_hovered;
    colors[ImGuiCol_TabSelected] = panel;
    colors[ImGuiCol_TabSelectedOverline] = accent;
    colors[ImGuiCol_TabDimmed] = background;
    colors[ImGuiCol_TabDimmedSelected] = panel;
    colors[ImGuiCol_DockingPreview] = accent_soft;
    colors[ImGuiCol_Separator] = ImVec4{0.22f, 0.22f, 0.25f, 1.0f};
    colors[ImGuiCol_TableHeaderBg] = frame;
    colors[ImGuiCol_TableRowBgAlt] = ImVec4{1.0f, 1.0f, 1.0f, 0.02f};

    const std::array<const char *, 4> font_candidates = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
    };
    ImGuiIO &io = ImGui::GetIO();
    for (const char *candidate : font_candidates)
    {
        std::error_code error_code;
        if (std::filesystem::exists(candidate, error_code))
        {
            io.Fonts->AddFontFromFileTTF(candidate, 15.0f);
            return;
        }
    }
    io.Fonts->AddFontDefault();
}
} // namespace editor
