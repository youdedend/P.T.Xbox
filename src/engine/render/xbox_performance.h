#pragma once

#include <algorithm>
#include <cstdint>

namespace pt::xbox {
struct RenderSize { uint32_t width, height; };

// Keep the swapchain at the display size. The existing D3D12 fitted-composite
// pass scales this fixed scene target to it; no per-frame target reallocations.
// Do not upscale a display smaller than the performance budget.
inline RenderSize PerformanceRenderSize(uint32_t width, uint32_t height) {
    if (!width || !height) return {width, height};
    const double scale = std::min({1.0, 1280.0 / static_cast<double>(width), 720.0 / static_cast<double>(height)});
    if (scale >= 1.0) return {width, height};
    const auto even = [](double n) { return std::max(2u, static_cast<uint32_t>(n) & ~1u); };
    return {even(width * scale), even(height * scale)};
}

// On a ~60 Hz display Present(1,0) already paces a 60 FPS cap. Sleeping again
// after that present adds a competing timer and can miss vblanks. Do not bypass
// 30 FPS or a 60 FPS cap on high-refresh/unknown-refresh displays.
inline bool DisplayPacesCap(bool vsync, int cap, float refresh_hz) {
    return vsync && cap == 60 && refresh_hz >= 59.0f && refresh_hz <= 60.5f;
}
}
