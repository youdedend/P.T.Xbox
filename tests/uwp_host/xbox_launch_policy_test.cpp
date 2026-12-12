#include "engine/platform/xbox_launch_policy.h"
#include <cstdio>

int main() {
    using pt::xbox::AutoStartReady;
    bool ok = AutoStartReady(true, false, true, true, false, false, true);
    ok = ok && !AutoStartReady(false, false, true, true, false, false, true);
    ok = ok && !AutoStartReady(true, true, true, true, false, false, true);
    ok = ok && !AutoStartReady(true, false, false, true, false, false, true);
    ok = ok && !AutoStartReady(true, false, true, false, false, false, true);
    ok = ok && !AutoStartReady(true, false, true, true, true, false, true);
    ok = ok && !AutoStartReady(true, false, true, true, false, true, true);
    ok = ok && !AutoStartReady(true, false, true, true, false, false, false);
    std::puts(ok ? "Xbox direct-start policy: PASS" : "Xbox direct-start policy: FAIL");
    return ok ? 0 : 1;
}
