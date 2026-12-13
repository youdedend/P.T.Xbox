#pragma once

#include <algorithm>
#include <cstring>
#include <cmath>
#include <imgui.h>

namespace pt::ui {
enum class XboxCardStyle { Standard, Primary, Secondary };
enum class XboxDataStatus { Ready, Searching, Missing };

// These labels are ASCII; preserve translated/game text on the normal text path.
inline float XboxTrackedWidth(ImFont* font, float size, float tracking, const char* text) {
    float width = 0.0f;
    for (const char* p = text; *p; ++p) {
        const char glyph[2]{*p, 0};
        width += font->CalcTextSizeA(size, 10000.0f, 0.0f, glyph).x;
        if (p[1]) width += tracking;
    }
    return width;
}
inline void XboxDrawTracked(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, float tracking,
                            ImU32 color, const char* text, const ImVec4* clip = nullptr) {
    float x = pos.x;
    for (const char* p = text; *p; ++p) {
        const char glyph[2]{*p, 0};
        dl->AddText(font, size, ImVec2(x, pos.y), color, glyph, nullptr, 0.0f, clip);
        x += font->CalcTextSizeA(size, 10000.0f, 0.0f, glyph).x + tracking;
    }
}

// Controller selection is the single source of highlight state. These widgets
// deliberately do not use ImGui's hover/selected frame styling.
inline bool XboxConceptCard(const char* id, const char* label, const char* value, const char* description,
                            bool selected, float width, float height, float scale, ImFont* font,
                            float label_size = 24.0f, bool icon = false, XboxCardStyle variant = XboxCardStyle::Standard) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(width, height));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + width, pos.y + height);
    const bool primary = variant == XboxCardStyle::Primary;
    const bool secondary = variant == XboxCardStyle::Secondary;
    const ImU32 fill = ImGui::GetColorU32(ImVec4(14/255.0f, 12/255.0f, 10/255.0f, primary ? 0.62f : secondary ? 0.52f : 0.72f));
    const ImU32 border = ImGui::GetColorU32(selected ? ImVec4(212/255.0f, 155/255.0f, 84/255.0f, 1.0f)
                                                    : ImVec4(234/255.0f, 226/255.0f, 214/255.0f, secondary ? 0.16f : 0.18f));
    const float rounding = 4.0f * scale;
    dl->AddRectFilled(pos, end, fill, rounding);
    if (selected) {
        const ImU32 glow = ImGui::GetColorU32(ImVec4(212/255.0f, 155/255.0f, 84/255.0f, 0.16f));
        dl->AddRect(ImVec2(pos.x + 2*scale, pos.y + 2*scale), ImVec2(end.x - 2*scale, end.y - 2*scale),
                    glow, rounding, 0, 3.0f * scale);
    }
    dl->AddRect(pos, end, border, rounding, 0, 1.0f * scale);
    const float text_size = label_size * scale;
    const float top = description ? pos.y + 16.0f * scale : pos.y + (height - text_size) * 0.5f;
    const float text_x = pos.x + (icon ? 64.0f : 24.0f) * scale;
    const ImVec4 text_clip(text_x, pos.y, end.x - (primary ? 58.0f : 12.0f)*scale, end.y);
    const ImU32 text_color = ImGui::GetColorU32(primary ? ImVec4(242/255.0f, 236/255.0f, 225/255.0f, 1.0f)
                                                       : ImVec4(234/255.0f, 226/255.0f, 214/255.0f, secondary ? 0.85f : 1.0f));
    if (secondary) XboxDrawTracked(dl, font, text_size, ImVec2(text_x, top), 0.7f*scale, text_color, label, &text_clip);
    else dl->AddText(font, text_size, ImVec2(text_x, top), text_color, label, nullptr, 0.0f, &text_clip);
    if (primary && value && *value) {
        const ImU32 arrow = ImGui::GetColorU32(ImVec4(234/255.0f, 226/255.0f, 214/255.0f, 0.85f));
        const float x = end.x - 30.0f * scale, y = pos.y + height * 0.5f;
        dl->AddLine(ImVec2(x - 8*scale, y - 10*scale), ImVec2(x, y), arrow, 1.5f * scale);
        dl->AddLine(ImVec2(x, y), ImVec2(x - 8*scale, y + 10*scale), arrow, 1.5f * scale);
    } else if (value && *value) {
        const ImVec2 value_size = font->CalcTextSizeA(text_size, 10000.0f, 0.0f, value);
        const ImVec4 value_clip(pos.x + width * 0.60f, pos.y, end.x - 12*scale, end.y);
        dl->AddText(font, text_size, ImVec2(std::max(value_clip.x, end.x - 24.0f * scale - value_size.x),
                                          pos.y + (height - text_size) * 0.5f),
                    ImGui::GetColorU32(ImVec4(194/255.0f, 183/255.0f, 169/255.0f, 1.0f)), value, nullptr, 0.0f, &value_clip);
    }
    if (description) {
        const ImVec4 desc_clip(pos.x + 24*scale, pos.y, end.x - 12*scale, end.y);
        dl->AddText(font, 19.0f * scale, ImVec2(desc_clip.x, pos.y + 55.0f * scale),
                    ImGui::GetColorU32(ImVec4(185/255.0f, 177/255.0f, 166/255.0f, 1.0f)), description, nullptr, 0.0f, &desc_clip);
    }
    return clicked;
}

inline void XboxFolderIcon(ImDrawList* dl, ImVec2 center, float scale) {
    const ImU32 c = ImGui::GetColorU32(ImVec4(232/255.0f, 224/255.0f, 210/255.0f, .72f));
    const float x = center.x - 13*scale, y = center.y;
    dl->AddRect(ImVec2(x, y - 7*scale), ImVec2(x + 26*scale, y + 9*scale), c, 2*scale, 0, 1.5f*scale);
    dl->AddLine(ImVec2(x + 2*scale, y - 7*scale), ImVec2(x + 2*scale, y - 10*scale), c, 1.5f*scale);
    dl->AddLine(ImVec2(x + 2*scale, y - 10*scale), ImVec2(x + 11*scale, y - 10*scale), c, 1.5f*scale);
}
inline void XboxRefreshIcon(ImDrawList* dl, ImVec2 center, float scale) {
    const ImU32 c = ImGui::GetColorU32(ImVec4(232/255.0f, 224/255.0f, 210/255.0f, .72f));
    const float angle = 2.25f, radius = 10.0f*scale;
    dl->PathArcTo(center, radius, -2.65f, angle, 22);
    dl->PathStroke(c, 0, 1.5f*scale);
    const ImVec2 tip(center.x + std::cos(angle)*radius, center.y + std::sin(angle)*radius);
    const ImVec2 tangent(-std::sin(angle), std::cos(angle));
    const ImVec2 normal(-tangent.y, tangent.x);
    dl->AddLine(tip, ImVec2(tip.x - tangent.x*6*scale + normal.x*3*scale,
                            tip.y - tangent.y*6*scale + normal.y*3*scale), c, 1.5f*scale);
    dl->AddLine(tip, ImVec2(tip.x - tangent.x*6*scale - normal.x*3*scale,
                            tip.y - tangent.y*6*scale - normal.y*3*scale), c, 1.5f*scale);
}

inline void XboxConceptStatusBar(float width, float height, float scale, ImFont* font, XboxDataStatus status) {
    const ImVec2 pos = ImGui::GetCursorScreenPos(), end(pos.x + width, pos.y + height);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, end, ImGui::GetColorU32(ImVec4(14/255.0f, 12/255.0f, 10/255.0f, 0.48f)), 4*scale);
    dl->AddRect(pos, end, ImGui::GetColorU32(ImVec4(234/255.0f, 226/255.0f, 214/255.0f, 0.14f)), 4*scale, 0, scale);
    const ImU32 dot = ImGui::GetColorU32(status == XboxDataStatus::Missing ? ImVec4(184/255.0f, 84/255.0f, 80/255.0f, 1.0f)
                                        : status == XboxDataStatus::Ready ? ImVec4(142/255.0f, 163/255.0f, 130/255.0f, 1.0f)
                                        : ImVec4(184/255.0f, 163/255.0f, 120/255.0f, 1.0f));
    dl->AddCircleFilled(ImVec2(pos.x + 22*scale, pos.y + height*.5f), 4*scale, dot, 12);
    // FILES FOUND reflects the actual presence checks; no hash verification is performed.
    const char* text = status == XboxDataStatus::Ready ? "GAME DATA READY"
                     : status == XboxDataStatus::Searching ? "SEARCHING CONNECTED STORAGE" : "GAME DATA NOT FOUND";
    const float size = 18*scale, tracking = 1.0f*scale, text_y = pos.y + (height-size)*.5f;
    const ImVec4 clip(pos.x + 40*scale, pos.y, end.x - 12*scale, end.y);
    const ImU32 text_color = ImGui::GetColorU32(ImVec4(234/255.0f, 226/255.0f, 214/255.0f, 0.88f));
    XboxDrawTracked(dl, font, size, ImVec2(clip.x, text_y), tracking, text_color, text, &clip);
    if (status == XboxDataStatus::Ready) {
        const float bullet_x = clip.x + XboxTrackedWidth(font, size, tracking, text) + 14*scale;
        dl->AddCircleFilled(ImVec2(bullet_x, pos.y + height*.5f), 1.8f*scale, text_color, 8);
        XboxDrawTracked(dl, font, size, ImVec2(bullet_x + 14*scale, text_y), tracking, text_color, "FILES FOUND", &clip);
    }
    ImGui::Dummy(ImVec2(width, height));
}

inline void XboxConceptTracking(const char* text, ImFont* font, float size, float tracking, ImU32 color) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    XboxDrawTracked(ImGui::GetWindowDrawList(), font, size, pos, tracking, color, text);
    ImGui::Dummy(ImVec2(std::max(1.0f, XboxTrackedWidth(font, size, tracking, text)), size));
}

inline void XboxBumperBadge(const char* text, float scale) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size(42.0f*scale, 27.0f*scale), end(pos.x + size.x, pos.y + size.y);
    ImGui::Dummy(size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, end, ImGui::GetColorU32(ImVec4(14/255.0f, 12/255.0f, 10/255.0f, .62f)), 4*scale);
    dl->AddRect(pos, end, ImGui::GetColorU32(ImVec4(234/255.0f, 226/255.0f, 214/255.0f, .18f)), 4*scale, 0, scale);
    ImFont* font = ImGui::GetFont();
    const float font_size = 16.0f*scale;
    const ImVec2 measure = font->CalcTextSizeA(font_size, 1000.0f, 0.0f, text);
    dl->AddText(font, font_size, ImVec2(pos.x + (size.x - measure.x)*.5f, pos.y + (size.y-font_size)*.5f),
                ImGui::GetColorU32(ImVec4(232/255.0f, 224/255.0f, 210/255.0f, .72f)), text);
}
} // namespace pt::ui
