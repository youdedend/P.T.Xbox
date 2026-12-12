#pragma once

#include <algorithm>

namespace pt::ui {
// Measurements traced from the selected 1568x882 concept, in 1920x1080 UI
// units. Coordinates are relative to the launcher body, not screen pixels.
struct XboxConceptLayout {
    float scale;
    float width;
    float left;
    float logo_y;
    float logo_height;
    float subtitle_y;
    float play_y;
    float play_height;
    float secondary_y;
    float secondary_height;
    float status_y;
    float status_height;
    float options_logo_y;
    float options_logo_height;
    float options_title_y;
    float options_rows_y;
    float option_height;
    float option_selected_height;
    float option_gap;
    float debug_width;
};
inline XboxConceptLayout XboxConcept(float ui_scale, float content_width) {
    const float s = std::clamp(ui_scale, 0.5f, 2.5f);
    const float left = 24.0f * s;
    const float width = std::max(1.0f, std::min(540.0f * s, content_width - 2.0f * left));
    return {s, width, left, 62.0f*s, 240.0f*s, 322.0f*s, 400.0f*s, 100.0f*s,
            528.0f*s, 70.0f*s, 642.0f*s, 103.0f*s, 94.0f*s, 110.0f*s,
            238.0f*s, 324.0f*s, 68.0f*s, 100.0f*s, 16.0f*s,
            std::min(510.0f*s, content_width)};
}
} // namespace pt::ui
