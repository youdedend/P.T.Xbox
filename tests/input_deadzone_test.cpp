#include "engine/platform/input.h"

#include <cmath>
#include <iostream>

namespace {
bool Near(float a, float b, float epsilon = 1e-4f) { return std::abs(a - b) <= epsilon; }
}

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* name) {
        if (!ok) { std::cerr << "FAIL: " << name << '\n'; ++failures; }
    };

    const glm::vec2 center = pt::ApplyRadialDeadZone({0.08f, 0.08f}, 0.2f);
    check(center == glm::vec2(0.0f), "radial center deadzone suppresses diagonal drift");

    const glm::vec2 diagonal = pt::ApplyRadialDeadZone({0.6f, 0.6f}, 0.2f);
    const float expected = (std::sqrt(0.72f) - 0.2f) / (0.8f * std::sqrt(2.0f));
    check(Near(diagonal.x, expected) && Near(diagonal.y, expected), "diagonal response preserves direction and rescales magnitude");

    const glm::vec2 full = pt::ApplyRadialDeadZone({1.0f, 0.0f}, 0.2f);
    check(Near(full.x, 1.0f) && Near(full.y, 0.0f), "full deflection reaches unit output");

    const glm::vec2 over = pt::ApplyRadialDeadZone({1.0f, 1.0f}, 0.2f);
    check(Near(glm::length(over), 1.0f), "diagonal input is clamped to unit magnitude");

    check(pt::ApplyRadialDeadZone({0.5f, 0.0f}, 2.0f) == glm::vec2(0.0f), "invalid deadzone is safely bounded");
    check(pt::ApplyRadialDeadZone({NAN, 0.0f}, 0.2f) == glm::vec2(0.0f), "non-finite input is suppressed");
    return failures == 0 ? 0 : 1;
}
