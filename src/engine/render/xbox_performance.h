#pragma once

#include <algorithm>
#include <cstdint>

namespace pt::xbox {
struct RenderSize { uint32_t width, height; };

// Stable serialized values: 0 is the existing 720p performance default.
inline constexpr int kResolution720p = 0;
inline constexpr int kResolution900p = 1;
inline constexpr int kResolution1080p = 2;
inline constexpr int kResolutionNative = 3;
inline constexpr int kResolutionCount = 4;
inline int NormalizeResolution(int value) {
    return value >= 0 && value < kResolutionCount ? value : kResolution720p;
}
inline int NextResolution(int value) { return (NormalizeResolution(value) + 1) % kResolutionCount; }
inline const char* ResolutionLabel(int value) {
    switch (NormalizeResolution(value)) {
    case kResolution900p: return "900p";
    case kResolution1080p: return "1080p";
    case kResolutionNative: return "Native";
    default: return "720p";
    }
}

// Keep the swapchain at the display size. The existing D3D12 fitted-composite
// scales a fixed scene target to it. Reallocate only when the selection or
// display actually changes. Presets are maxima and never supersample the TV.
inline RenderSize SelectedRenderSize(uint32_t width, uint32_t height, int selection) {
    if (!width || !height) return {width, height};
    const int choice = NormalizeResolution(selection);
    if (choice == kResolutionNative) return {width, height};
    const uint32_t limits[][2] = {{1280, 720}, {1600, 900}, {1920, 1080}};
    const double scale = std::min({1.0, static_cast<double>(limits[choice][0]) / width,
                                   static_cast<double>(limits[choice][1]) / height});
    if (scale >= 1.0) return {width, height};
    const auto even = [](double n) { return std::max(2u, static_cast<uint32_t>(n) & ~1u); };
    return {std::min(width, even(width * scale)), std::min(height, even(height * scale))};
}

// The experimental EASU composite is only used for an actual SDR upscale.
inline bool Fsr1Eligible(bool enabled, bool sdr, bool xr, RenderSize input, RenderSize output) {
    return enabled && sdr && !xr && input.width && input.height &&
           output.width >= input.width && output.height >= input.height &&
           (output.width > input.width || output.height > input.height);
}

// Present(1,0) already paces a 60 FPS cap on a ~60 Hz display. Do not bypass
// 30 FPS or a 60 FPS cap on high-refresh/unknown-refresh displays.
inline bool DisplayPacesCap(bool vsync, int cap, float refresh_hz) {
    return vsync && cap == 60 && refresh_hz >= 59.0f && refresh_hz <= 60.5f;
}
}
