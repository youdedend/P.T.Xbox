#include "engine/ui/xbox_ui_layout.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>

int main() {
    const auto near = [](float a, float b) { return std::abs(a - b) < 0.0001f; };
    bool ok = true;
    for (const float scale : {0.5f, 1.0f, 2.0f}) {
        const auto uv = pt::ui::XboxCover(1536, 864, 1920 * scale, 1080 * scale);
        ok = ok && near(uv.left, 0) && near(uv.top, 0) && near(uv.right, 1) && near(uv.bottom, 1);
    }
    const auto narrow = pt::ui::XboxCover(1536, 864, 1024, 768);
    ok = ok && narrow.left > 0 && narrow.right < 1 && near(narrow.top, 0) && near(narrow.bottom, 1);
    ok = ok && near((1536 * (narrow.right - narrow.left)) / 864, 4.0f / 3.0f);
    const auto wide = pt::ui::XboxCover(1536, 864, 2560, 1080);
    ok = ok && wide.top > 0 && wide.bottom < 1 && near(wide.left, 0) && near(wide.right, 1);
    ok = ok && near(1536 / (864 * (wide.bottom - wide.top)), 2560.0f / 1080.0f);
    ok = ok && std::abs(pt::ui::XboxMebibytes(53010432.0) - 50.5546875) < 0.0001;
    ok = ok && std::abs(pt::ui::XboxMebibytes(3986266522.0) - 3801.6) < 0.1;
    std::puts(ok ? "Xbox UI cover geometry: PASS" : "Xbox UI cover geometry: FAIL");
    return ok ? 0 : 1;
}
