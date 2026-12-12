#include "engine/platform/xbox_log_policy.h"
#include <cstdio>
int main() {
    using namespace pt::xbox;
    bool ok = PathInside(L"Q:\\Users\\App\\LocalState\\game", L"q:/users/app/localstate") &&
              !PathInside(L"Q:\\Users\\App\\LocalStateOther\\game", L"Q:\\Users\\App\\LocalState") &&
              !PathInside(L"E:\\PT", L"Q:\\Users\\App\\LocalState") &&
              !PathInside(L"E:\\PT", L"") && PathInside(L"Q:\\anywhere", L"Q:\\") &&
              IsDiagnosticFile("pt.log") && IsDiagnosticFile("PT_BOOT.LOG") && IsDiagnosticFile("pt.prev.log") &&
              IsDiagnosticFile("pt_boot-export.log") && !IsDiagnosticFile("texture.qar") && !IsDiagnosticFile("pt.dat");
    std::puts(ok ? "Xbox log location and copy policy: PASS" : "Xbox log location and copy policy: FAIL");
    return ok ? 0 : 1;
}
