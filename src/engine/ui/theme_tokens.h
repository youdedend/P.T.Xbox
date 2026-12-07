#pragma once

#include <imgui.h>

namespace pt::ui {

// P.T.'s utilitarian, low-luminance palette: warm paper for reading, oxidized brass
// for navigation, and a restrained red only for destructive/error states.
struct ThemeTokens {
    static constexpr float safe_margin_x = 0.05f;
    static constexpr float safe_margin_y = 0.045f;
    static constexpr float minimum_body_px_at_1080p = 26.0f;

    static inline const ImVec4 background{0.055f, 0.050f, 0.047f, 0.98f};
    static inline const ImVec4 surface{0.105f, 0.095f, 0.085f, 0.98f};
    static inline const ImVec4 raised_surface{0.16f, 0.145f, 0.125f, 1.0f};
    static inline const ImVec4 text{0.91f, 0.88f, 0.80f, 1.0f};
    static inline const ImVec4 muted_text{0.62f, 0.59f, 0.53f, 1.0f};
    static inline const ImVec4 accent{0.72f, 0.55f, 0.29f, 1.0f};
    static inline const ImVec4 accent_hover{0.86f, 0.68f, 0.39f, 1.0f};
    static inline const ImVec4 danger{0.73f, 0.22f, 0.19f, 1.0f};
};

inline void ApplyThemeTokens() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(24.0f, 20.0f);
    style.FramePadding = ImVec2(14.0f, 10.0f);
    style.ItemSpacing = ImVec2(14.0f, 12.0f);
    style.ItemInnerSpacing = ImVec2(10.0f, 8.0f);
    style.ScrollbarSize = 22.0f;
    style.GrabMinSize = 20.0f;
    style.WindowRounding = 3.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 2.0f;
    style.PopupRounding = 3.0f;
    style.Colors[ImGuiCol_Text] = ThemeTokens::text;
    style.Colors[ImGuiCol_TextDisabled] = ThemeTokens::muted_text;
    style.Colors[ImGuiCol_WindowBg] = ThemeTokens::background;
    style.Colors[ImGuiCol_ChildBg] = ThemeTokens::surface;
    style.Colors[ImGuiCol_PopupBg] = ThemeTokens::surface;
    style.Colors[ImGuiCol_Border] = ImVec4(0.37f, 0.32f, 0.25f, 0.72f);
    style.Colors[ImGuiCol_FrameBg] = ThemeTokens::surface;
    style.Colors[ImGuiCol_FrameBgHovered] = ThemeTokens::raised_surface;
    style.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.23f, 0.20f, 0.16f, 1.0f);
    style.Colors[ImGuiCol_TitleBg] = ThemeTokens::background;
    style.Colors[ImGuiCol_TitleBgActive] = ThemeTokens::surface;
    style.Colors[ImGuiCol_Button] = ImVec4(0.27f, 0.22f, 0.15f, 1.0f);
    style.Colors[ImGuiCol_ButtonHovered] = ThemeTokens::accent;
    style.Colors[ImGuiCol_ButtonActive] = ThemeTokens::accent_hover;
    style.Colors[ImGuiCol_Header] = ImVec4(0.28f, 0.23f, 0.16f, 1.0f);
    style.Colors[ImGuiCol_HeaderHovered] = ThemeTokens::accent;
    style.Colors[ImGuiCol_HeaderActive] = ThemeTokens::accent_hover;
    style.Colors[ImGuiCol_CheckMark] = ThemeTokens::accent_hover;
    style.Colors[ImGuiCol_SliderGrab] = ThemeTokens::accent;
    style.Colors[ImGuiCol_SliderGrabActive] = ThemeTokens::accent_hover;
    style.Colors[ImGuiCol_NavHighlight] = ThemeTokens::accent_hover;
    style.Colors[ImGuiCol_PlotHistogram] = ThemeTokens::danger;
}

} // namespace pt::ui
