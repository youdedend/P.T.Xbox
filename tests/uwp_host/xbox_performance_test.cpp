#include "engine/render/xbox_performance.h"
#include <cstdio>
using namespace pt::xbox;
static bool size(uint32_t w, uint32_t h, int choice, uint32_t expected_w, uint32_t expected_h) {
    const auto r = SelectedRenderSize(w, h, choice);
    return r.width == expected_w && r.height == expected_h;
}
int main() {
    bool ok = size(3840, 2160, 0, 1280, 720) && size(1920, 1080, 0, 1280, 720) &&
              size(3840, 2160, 1, 1600, 900) && size(1920, 1080, 1, 1600, 900) &&
              size(3840, 2160, 2, 1920, 1080) && size(1920, 1080, 2, 1920, 1080) &&
              size(3840, 2160, 3, 3840, 2160) && size(1920, 1080, 3, 1920, 1080) &&
              size(1280, 720, 2, 1280, 720) && size(800, 600, 1, 800, 600) &&
              size(1024, 768, 0, 960, 720) && size(2560, 1080, 1, 1600, 674) &&
              size(0, 1080, 2, 0, 1080) && size(1920, 0, 3, 1920, 0) &&
              size(1, 10000, 0, 1, 720) && size(3840, 2160, -1, 1280, 720) &&
              NormalizeResolution(99) == 0 && NextResolution(3) == 0 && NextResolution(0) == 1;
    ok = ok && Fsr1Eligible(true, true, false, {1280, 720}, {1920, 1080}) &&
         !Fsr1Eligible(false, true, false, {1280, 720}, {1920, 1080}) &&
         !Fsr1Eligible(true, false, false, {1280, 720}, {1920, 1080}) &&
         !Fsr1Eligible(true, true, true, {1280, 720}, {1920, 1080}) &&
         !Fsr1Eligible(true, true, false, {1920, 1080}, {1920, 1080}) &&
         !Fsr1Eligible(true, true, false, {1920, 1080}, {1280, 720}) &&
         !Fsr1Eligible(true, true, false, {0, 720}, {1920, 1080});
    ok = ok && DisplayPacesCap(true, 60, 59.94f) && DisplayPacesCap(true, 60, 60.0f) &&
         !DisplayPacesCap(false, 60, 60.0f) && !DisplayPacesCap(true, 30, 60.0f) &&
         !DisplayPacesCap(true, 60, 120.0f) && !DisplayPacesCap(true, 60, 0.0f);
    std::puts(ok ? "Xbox performance policy: PASS" : "Xbox performance policy: FAIL");
    return ok ? 0 : 1;
}
