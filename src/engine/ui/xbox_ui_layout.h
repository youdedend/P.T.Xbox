#pragma once

#include <algorithm>

namespace pt::ui {

// DeviceLocalUsage reports bytes, not MiB.
inline double XboxMebibytes(double bytes) { return bytes / (1024.0 * 1024.0); }

// Normalized crop for aspect-preserving, centered cover on a CoreWindow viewport.
struct XboxCoverUv { float left, top, right, bottom; };
inline XboxCoverUv XboxCover(float image_width, float image_height, float view_width, float view_height) {
    const float image_aspect = std::max(image_width, 1.0f) / std::max(image_height, 1.0f);
    const float view_aspect = std::max(view_width, 1.0f) / std::max(view_height, 1.0f);
    XboxCoverUv uv{0.0f, 0.0f, 1.0f, 1.0f};
    if (view_aspect > image_aspect) {
        uv.top = (1.0f - image_aspect / view_aspect) * 0.5f;
        uv.bottom = 1.0f - uv.top;
    } else {
        uv.left = (1.0f - view_aspect / image_aspect) * 0.5f;
        uv.right = 1.0f - uv.left;
    }
    return uv;
}

}  // namespace pt::ui
