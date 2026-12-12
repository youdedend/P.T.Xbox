#pragma once

#include <algorithm>
#include <cstring>
#include <imgui.h>

namespace pt::ui {
// Controller selection is the single source of highlight state. These widgets
// deliberately do not use ImGui's hover/selected frame styling.
inline bool XboxConceptCard(const char* id, const char* label, const char* value, const char* description,
                            bool selected, float width, float height, float scale, ImFont* font,
                            float label_size = 24.0f, bool icon = false) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(width, height));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + width, pos.y + height);
    dl->AddRectFilled(pos, end, selected ? IM_COL32(27, 23, 19, 225) : IM_COL32(24, 24, 24, 210), 6.0f * scale);
    dl->AddRect(pos, end, selected ? IM_COL32(225, 167, 103, 255) : IM_COL32(88, 82, 74, 135),
                6.0f * scale, 0, (selected ? 2.0f : 1.0f) * scale);
    const float text_size = label_size * scale;
    const float top = description ? pos.y + 16.0f * scale : pos.y + (height - text_size) * 0.5f;
    dl->AddText(font, text_size, ImVec2(pos.x + (icon ? 64.0f : 24.0f) * scale, top), IM_COL32(244, 237, 224, 255), label);
    if (value && *value) {
        const ImVec2 value_size = font->CalcTextSizeA(text_size, 10000.0f, 0.0f, value);
        dl->AddText(font, text_size, ImVec2(std::max(pos.x + width * 0.62f, end.x - 24.0f * scale - value_size.x),
                                          pos.y + (height - text_size) * 0.5f),
                    IM_COL32(194, 183, 169, 255), value);
    }
    if (description) dl->AddText(font, 19.0f * scale, ImVec2(pos.x + 24.0f * scale, pos.y + 55.0f * scale),
                                 IM_COL32(185, 177, 166, 255), description);
    return clicked;
}
inline void XboxConceptTracking(const char* text, ImFont* font, float size, float tracking, ImU32 color) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float x = pos.x;
    // This title is intentionally ASCII; game translations are not rendered here.
    for (const char* p = text; *p; ++p) {
        char glyph[2]{*p, 0};
        dl->AddText(font, size, ImVec2(x, pos.y), color, glyph);
        x += font->CalcTextSizeA(size, 1000.0f, 0.0f, glyph).x + tracking;
    }
    ImGui::Dummy(ImVec2(std::max(1.0f, x - pos.x), size));
}
}
