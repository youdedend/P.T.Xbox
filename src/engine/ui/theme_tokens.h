#pragma once

#include <imgui.h>

#ifdef PT_XBOX_UWP
#include <system_error>
#include <filesystem>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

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


#ifdef PT_XBOX_UWP
// 10-foot UI: ImGui's default 13 px bitmap font is unreadable on a TV. Load the bundled
// NotoSans at 30 px for a 1080p target; ImGui scales the atlas with the display, and the
// pre-game status screen additionally applies SetWindowFontScale for 1440p/4K.
//
// Also fixes the "?" glyphs seen in the screenshot: those came from em-dashes and curly
// quotes that the bitmap font lacks. Loading a real TTF covers them, and the status screen
// is written with ASCII-only punctuation for text that must survive any font fallback.
inline void LoadBootstrapFont() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.Fonts->Fonts.Size > 0) {
        return; // already built (a second Init would assert)
    }
    // ExecutableDir() is the MSIX install folder on UWP; uwp/CMakeLists.txt stages assets/fonts.
    wchar_t module[32768]{};
    ::GetModuleFileNameW(nullptr, module, 32768);
    const std::filesystem::path base = std::filesystem::path(module).parent_path() / "fonts";
    const std::filesystem::path latin = base / "NotoSans.ttf";
    std::error_code ec;
    if (std::filesystem::is_regular_file(latin, ec)) {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.PixelSnapH = true;
        // GetGlyphRangesDefault covers Basic+Extended Latin and the typographic punctuation
        // (em dash, curly quotes) that rendered as '?' with the bitmap font.
        if (io.Fonts->AddFontFromFileTTF(latin.string().c_str(), 30.0f, &cfg, io.Fonts->GetGlyphRangesDefault()) !=
            nullptr) {
            return; // first font becomes the default
        }
    }
    io.Fonts->AddFontDefault(); // last resort; keeps the screen readable at 1x
}
#endif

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
