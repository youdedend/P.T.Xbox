// Pure unit test for D3D12 fence completion semantics. GetCompletedValue() returns UINT64_MAX
// after device removal; that sentinel must never retire queued resources as if work completed.
#include "engine/render/d3d12/fence_status.h"

#include <cstdio>
#include <limits>

namespace {

int failures = 0;

void Check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    failures += ok ? 0 : 1;
}

} // namespace

int main() {
    using pt::d3d12::FenceDeviceRemoved;
    using pt::d3d12::FenceValueReached;
    using pt::d3d12::kFenceDeviceRemoved;

    Check(FenceValueReached(7, 7), "a fence value retires when completed equals the target");
    Check(FenceValueReached(8, 7), "a fence value retires when completed is beyond the target");
    Check(!FenceValueReached(6, 7), "a fence value does not retire before its target");
    Check(FenceDeviceRemoved(kFenceDeviceRemoved), "UINT64_MAX is recognized as the device-removed sentinel");
    Check(!FenceValueReached(kFenceDeviceRemoved, 7), "device removal does not mark ordinary queued work complete");
    Check(!FenceValueReached(kFenceDeviceRemoved, kFenceDeviceRemoved), "the device-removed sentinel never satisfies a target");
    Check(!FenceDeviceRemoved(std::numeric_limits<uint64_t>::max() - 1), "the value below UINT64_MAX is not the removal sentinel");

    if (failures == 0) {
        std::printf("ALL D3D12 FENCE-STATUS CHECKS PASSED\n");
        return 0;
    }
    std::printf("%d CHECK(S) FAILED\n", failures);
    return 1;
}
