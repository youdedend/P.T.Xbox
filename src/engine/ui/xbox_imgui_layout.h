#pragma once

#include <algorithm>
#include <imgui.h>

namespace pt::ui {
// Selectable does not support the negative-width fill convention used by
// Button. A negative width clips its label to a sliver at the left edge.
inline bool XboxSelectable(const char* label, bool selected, float height) {
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    return ImGui::Selectable(label, selected, 0, ImVec2(width, height));
}
}
