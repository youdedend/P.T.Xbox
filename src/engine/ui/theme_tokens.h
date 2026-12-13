#pragma once

#include <imgui.h>
#include "engine/ui/xbox_ui_layout.h"

#ifdef PT_XBOX_UWP
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stb_image.h>
#include "uwp_platform.h"
#endif

namespace pt::ui {

// P.T.'s utilitarian, low-luminance palette: warm paper for reading, oxidized brass
// for navigation, and a restrained red only for destructive/error states.
struct ThemeTokens {
    static constexpr float safe_margin_x = 0.05f;
    static constexpr float safe_margin_y = 0.05f;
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
// Pack the official CC0 prompt sprites and the setup photograph into the same RGBA atlas as
// ImGui's fonts. The D3D12 backend owns the upload, so the browser/debug UI uses no second
// texture heap and does not bypass the engine's existing descriptor allocation path.
enum class XboxAtlasImage : size_t {
    Forest, Hallway, Logo,
    A, B, X, Y,
    LB, RB, Dpad,
    View, Menu, LS, RS,
    Count,
};

struct XboxAtlasRect {
    ImFontAtlasRectId id = ImFontAtlasRectId_Invalid;
    int width = 0;
    int height = 0;
};

inline std::array<XboxAtlasRect, static_cast<size_t>(XboxAtlasImage::Count)>& XboxAtlasRects() {
    static std::array<XboxAtlasRect, static_cast<size_t>(XboxAtlasImage::Count)> rects{};
    return rects;
}

inline ImFont*& XboxHeaderFontStorage() {
    static ImFont* font = nullptr;
    return font;
}

inline ImFont*& XboxMonoFontStorage() {
    static ImFont* font = nullptr;
    return font;
}

inline std::filesystem::path XboxPackageRoot() {
    const std::filesystem::path installed = pt::uwp::InstalledPackageFolder();
    if (!installed.empty()) return installed;

    wchar_t module[32768]{};
    const DWORD length = ::GetModuleFileNameW(nullptr, module, static_cast<DWORD>(std::size(module)));
    if (length == 0 || length >= std::size(module)) return {};
    return std::filesystem::path(std::wstring(module, length)).parent_path();
}

inline bool ReadPackageAsset(const std::filesystem::path& path, std::vector<unsigned char>& bytes) {
    std::FILE* file = pt::uwp::OpenFileFromApp(path, "rb");
    if (!file) return false;
    if (std::fseek(file, 0, SEEK_END) != 0) {
        std::fclose(file);
        return false;
    }
    const long length = std::ftell(file);
    if (length <= 0 || length > 16 * 1024 * 1024 || std::fseek(file, 0, SEEK_SET) != 0) {
        std::fclose(file);
        return false;
    }
    bytes.resize(static_cast<size_t>(length));
    const size_t got = std::fread(bytes.data(), 1, bytes.size(), file);
    std::fclose(file);
    if (got != bytes.size()) {
        bytes.clear();
        return false;
    }
    return true;
}

inline ImFont* AddPackageFont(ImFontAtlas* atlas, const std::filesystem::path& path, float pixels,
                              ImFontConfig config, const ImWchar* glyph_ranges) {
    std::vector<unsigned char> bytes;
    if (!atlas || !ReadPackageAsset(path, bytes) || bytes.size() > static_cast<size_t>(0x7fffffff)) return nullptr;
    void* owned = IM_ALLOC(bytes.size());
    if (!owned) return nullptr;
    std::memcpy(owned, bytes.data(), bytes.size());
    return atlas->AddFontFromMemoryTTF(owned, static_cast<int>(bytes.size()), pixels, &config, glyph_ranges);
}

struct XboxAtlasUpload {
    XboxAtlasImage image;
    ImFontAtlasRectId id = ImFontAtlasRectId_Invalid;
    int width = 0;
    int height = 0;
    std::vector<unsigned char> rgba;
};

inline bool DecodePackagePng(const std::filesystem::path& path, bool crop_alpha, XboxAtlasUpload& out) {
    std::vector<unsigned char> encoded;
    if (!ReadPackageAsset(path, encoded) || encoded.size() > static_cast<size_t>(0x7fffffff)) return false;
    int width = 0, height = 0, channels = 0;
    unsigned char* decoded = stbi_load_from_memory(encoded.data(), static_cast<int>(encoded.size()), &width, &height, &channels, 4);
    if (!decoded || width <= 0 || height <= 0 || width > 8192 || height > 8192) {
        if (decoded) stbi_image_free(decoded);
        return false;
    }

    int x0 = 0, y0 = 0, x1 = width, y1 = height;
    if (crop_alpha) {
        x0 = width;
        y0 = height;
        x1 = y1 = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (decoded[(static_cast<size_t>(y) * width + x) * 4 + 3] == 0) continue;
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x + 1);
                y1 = std::max(y1, y + 1);
            }
        }
        if (x0 >= x1 || y0 >= y1) {
            x0 = y0 = 0;
            x1 = width;
            y1 = height;
        }
    }

    out.width = x1 - x0;
    out.height = y1 - y0;
    out.rgba.resize(static_cast<size_t>(out.width) * out.height * 4);
    for (int y = 0; y < out.height; ++y) {
        const unsigned char* row = decoded + (static_cast<size_t>(y + y0) * width + x0) * 4;
        std::memcpy(out.rgba.data() + static_cast<size_t>(y) * out.width * 4, row, static_cast<size_t>(out.width) * 4);
    }
    stbi_image_free(decoded);
    return true;
}

inline void LoadXboxAtlasImages(ImFontAtlas* atlas, const std::filesystem::path& package_root) {
    if (!atlas || package_root.empty()) return;
    auto& records = XboxAtlasRects();
    if (records[static_cast<size_t>(XboxAtlasImage::Forest)].id != ImFontAtlasRectId_Invalid) return;

    struct Definition {
        XboxAtlasImage image;
        const char* file;
        bool crop;
    };
    static constexpr Definition definitions[] = {
        {XboxAtlasImage::Forest, "SetupBackground.png", false},
        {XboxAtlasImage::Hallway, "HallwayBackground.png", false},
        {XboxAtlasImage::Logo, "SplashScreen.png", true},
        {XboxAtlasImage::A, "icons/xbox_button_a.png", true},
        {XboxAtlasImage::B, "icons/xbox_button_b.png", true},
        {XboxAtlasImage::X, "icons/xbox_button_x.png", true},
        {XboxAtlasImage::Y, "icons/xbox_button_y.png", true},
        {XboxAtlasImage::LB, "icons/xbox_lb.png", true},
        {XboxAtlasImage::RB, "icons/xbox_rb.png", true},
        {XboxAtlasImage::Dpad, "icons/xbox_dpad.png", true},
        {XboxAtlasImage::View, "icons/xbox_button_view.png", true},
        {XboxAtlasImage::Menu, "icons/xbox_button_menu.png", true},
        {XboxAtlasImage::LS, "icons/xbox_ls.png", true},
        {XboxAtlasImage::RS, "icons/xbox_rs.png", true},
    };

    std::vector<XboxAtlasUpload> uploads;
    uploads.reserve(std::size(definitions));
    for (const Definition& def : definitions) {
        XboxAtlasUpload upload{};
        upload.image = def.image;
        if (!DecodePackagePng(package_root / "Assets" / def.file, def.crop, upload)) continue;
        upload.id = atlas->AddCustomRect(upload.width, upload.height);
        if (upload.id == ImFontAtlasRectId_Invalid) continue;
        uploads.push_back(std::move(upload));
    }

    // Build RGBA so the colored CC0 sprites remain intact. The atlas is still unlocked here;
    // the UWP D3D12 backend performs the normal upload on its first NewFrame.
    atlas->TexPixelsUseColors = true;
    unsigned char* pixels = nullptr;
    int atlas_width = 0, atlas_height = 0, bpp = 0;
    atlas->GetTexDataAsRGBA32(&pixels, &atlas_width, &atlas_height, &bpp);
    if (!pixels || bpp != 4 || atlas_width <= 0 || atlas_height <= 0) return;

    for (const XboxAtlasUpload& upload : uploads) {
        ImFontAtlasRect rect;
        if (!atlas->GetCustomRect(upload.id, &rect) || rect.w != upload.width || rect.h != upload.height ||
            rect.x + rect.w > atlas_width || rect.y + rect.h > atlas_height) continue;
        for (int y = 0; y < rect.h; ++y) {
            unsigned char* destination = pixels + (static_cast<size_t>(rect.y + y) * atlas_width + rect.x) * 4;
            const unsigned char* source = upload.rgba.data() + static_cast<size_t>(y) * rect.w * 4;
            std::memcpy(destination, source, static_cast<size_t>(rect.w) * 4);
        }
        XboxAtlasRect& stored = records[static_cast<size_t>(upload.image)];
        stored.id = upload.id;
        stored.width = upload.width;
        stored.height = upload.height;
    }
}

inline bool GetXboxAtlasRect(XboxAtlasImage image, ImFontAtlasRect& rect) {
    if (!ImGui::GetCurrentContext()) return false;
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (!atlas) return false;
    const XboxAtlasRect& stored = XboxAtlasRects()[static_cast<size_t>(image)];
    return stored.id != ImFontAtlasRectId_Invalid && atlas->GetCustomRect(stored.id, &rect);
}

inline ImFont* XboxHeaderFont() { return XboxHeaderFontStorage(); }
inline ImFont* XboxMonoFont() { return XboxMonoFontStorage(); }

// The Xbox CoreWindow can have a non-16:9 work area: cover it by cropping, never
// stretching the supplied hallway. The packaged forest stays as a failure fallback.
inline void DrawXboxForestBackground(const ImVec4& scrim = ImVec4(0.035f, 0.030f, 0.025f, 0.18f)) {
    if (!ImGui::GetCurrentContext()) return;
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (!atlas) return;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImDrawList* draw = ImGui::GetBackgroundDrawList(viewport);
    const ImVec2 lo = viewport->WorkPos;
    const ImVec2 hi(lo.x + viewport->WorkSize.x, lo.y + viewport->WorkSize.y);
    ImFontAtlasRect rect;
    if (GetXboxAtlasRect(XboxAtlasImage::Hallway, rect) || GetXboxAtlasRect(XboxAtlasImage::Forest, rect)) {
        const XboxCoverUv crop = XboxCover(static_cast<float>(rect.w), static_cast<float>(rect.h),
                                               viewport->WorkSize.x, viewport->WorkSize.y);
        const float du = rect.uv1.x - rect.uv0.x, dv = rect.uv1.y - rect.uv0.y;
        const ImVec2 uv0(rect.uv0.x + du * crop.left, rect.uv0.y + dv * crop.top);
        const ImVec2 uv1(rect.uv0.x + du * crop.right, rect.uv0.y + dv * crop.bottom);
        draw->AddImage(atlas->TexRef, lo, hi, uv0, uv1);
    } else {
        draw->AddRectFilled(lo, hi, IM_COL32(14, 13, 12, 255));
    }
    draw->AddRectFilled(lo, hi, ImGui::GetColorU32(scrim));
    // Lightweight gradients over the unchanged hallway photo; no blur target
    // or additional texture allocation is required on the Xbox GPU.
    const ImU32 dark_left = IM_COL32(8, 7, 6, 184), transparent = IM_COL32(8, 7, 6, 0);
    draw->AddRectFilledMultiColor(lo, ImVec2(lo.x + viewport->WorkSize.x * 0.42f, hi.y),
                                  dark_left, transparent, transparent, dark_left);
    const float top_bottom = lo.y + viewport->WorkSize.y * 0.23f;
    const float top_fade = lo.x + viewport->WorkSize.x * 0.39f;
    draw->AddRectFilledMultiColor(lo, ImVec2(top_fade, top_bottom),
                                  IM_COL32(8, 7, 6, 130), IM_COL32(8, 7, 6, 130), transparent, transparent);
    draw->AddRectFilledMultiColor(ImVec2(top_fade, lo.y), ImVec2(lo.x + viewport->WorkSize.x * 0.49f, top_bottom),
                                  IM_COL32(8, 7, 6, 130), transparent, transparent, transparent);
    draw->AddRectFilledMultiColor(ImVec2(lo.x, hi.y - viewport->WorkSize.y * 0.19f), hi,
                                  transparent, transparent, IM_COL32(8, 7, 6, 155), IM_COL32(8, 7, 6, 155));
}

inline void DrawXboxLogo(float height) {
    ImFontAtlasRect rect;
    if (GetXboxAtlasRect(XboxAtlasImage::Logo, rect)) {
        const float width = height * static_cast<float>(rect.w) / static_cast<float>(std::max(static_cast<int>(rect.h), 1));
        ImGui::Image(ImGui::GetIO().Fonts->TexRef, ImVec2(width, height), rect.uv0, rect.uv1);
    } else {
        ImGui::TextUnformatted("P.T.");
    }
}

inline void DrawXboxPromptHint(XboxAtlasImage image, const char* text, float height = 32.0f) {
    ImFontAtlasRect rect;
    if (GetXboxAtlasRect(image, rect)) {
        const float width = height * static_cast<float>(rect.w) / static_cast<float>(std::max(static_cast<int>(rect.h), 1));
        ImGui::ImageWithBg(ImGui::GetIO().Fonts->TexRef, ImVec2(width, height), rect.uv0, rect.uv1,
                           ImVec4(0, 0, 0, 0), ImVec4(232/255.0f, 224/255.0f, 210/255.0f, 0.72f));
    } else {
        ImGui::Dummy(ImVec2(height, height));
    }
    if (text && *text) {
        ImGui::SameLine(0.0f, height * 0.27f);
        ImGui::TextUnformatted(text);
    }
}

inline void PushXboxHeaderFont() {
    if (ImFont* font = XboxHeaderFont()) ImGui::PushFont(font, font->LegacySize);
}
inline void PopXboxHeaderFont() {
    if (XboxHeaderFont()) ImGui::PopFont();
}
inline void PushXboxMonoFont() {
    if (ImFont* font = XboxMonoFont()) ImGui::PushFont(font, font->LegacySize);
}
inline void PopXboxMonoFont() {
    if (XboxMonoFont()) ImGui::PopFont();
}

// Load all packaged UI resources before the first D3D12 ImGui frame. Source Sans 3 is the
// readable default; Cinzel is reserved for page titles and Source Code Pro for paths/logs.
inline void LoadBootstrapFont() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.Fonts->Fonts.Size == 0) {
        const std::filesystem::path fonts = XboxPackageRoot() / "fonts";
        ImFontConfig config;
        config.OversampleH = 2;
        config.OversampleV = 1;
        config.PixelSnapH = true;
        ImFont* body = AddPackageFont(io.Fonts, fonts / "PT-Body-Sans.ttf", 30.0f, config, io.Fonts->GetGlyphRangesDefault());
        if (!body) body = AddPackageFont(io.Fonts, fonts / "NotoSans.ttf", 30.0f, config, io.Fonts->GetGlyphRangesDefault());
        if (!body) body = io.Fonts->AddFontDefault();
        ImFont* header = AddPackageFont(io.Fonts, fonts / "Cinzel-SemiBold.ttf", 40.0f, config, io.Fonts->GetGlyphRangesDefault());
        ImFont* mono = AddPackageFont(io.Fonts, fonts / "PT-Code-Mono.ttf", 24.0f, config, io.Fonts->GetGlyphRangesDefault());
        XboxHeaderFontStorage() = header ? header : body;
        XboxMonoFontStorage() = mono ? mono : body;
    }
    LoadXboxAtlasImages(io.Fonts, XboxPackageRoot());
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
