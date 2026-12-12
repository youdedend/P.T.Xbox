#include "engine/render/xbox_performance.h"
#include <cstdio>
using pt::xbox::PerformanceRenderSize;
static bool size(uint32_t w, uint32_t h, uint32_t expected_w, uint32_t expected_h) {
    const auto r = PerformanceRenderSize(w, h);
    return r.width == expected_w && r.height == expected_h;
}
int main() {
    bool ok = size(1920, 1080, 1280, 720) && size(3840, 2160, 1280, 720) &&
              size(1280, 720, 1280, 720) && size(1024, 768, 960, 720) &&
              size(800, 600, 800, 600) && size(0, 1080, 0, 1080);
    ok = ok && pt::xbox::DisplayPacesCap(true, 60, 59.94f) && pt::xbox::DisplayPacesCap(true, 60, 60.0f) &&
         !pt::xbox::DisplayPacesCap(false, 60, 60.0f) && !pt::xbox::DisplayPacesCap(true, 30, 60.0f) &&
         !pt::xbox::DisplayPacesCap(true, 60, 120.0f) && !pt::xbox::DisplayPacesCap(true, 60, 0.0f);
    std::puts(ok ? "Xbox performance policy: PASS" : "Xbox performance policy: FAIL");
    return ok ? 0 : 1;
}
