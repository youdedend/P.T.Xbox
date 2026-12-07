// Unit test for the DXGI adapter accept/skip rule (src/engine/render/d3d12/present/d3d12_adapter_select.h).
// No GPU and no D3D12 device: the rule is pure data on DXGI_ADAPTER_DESC1, so a Windows host
// can prove the Xbox Series S/X bring-up failure (build 2bcd9bc: "no hardware adapter has a
// DirectX 12 device at feature level 0xb000") cannot come back.
//
// Host: cmake -S tests/uwp_host -B build-host-tests && cmake --build build-host-tests --config Release

#ifdef _WIN32

#include "engine/render/d3d12/present/d3d12_adapter_select.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void Check(bool ok, const std::string& label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label.c_str());
    failures += ok ? 0 : 1;
}

DXGI_ADAPTER_DESC1 MakeAdapter(UINT vendor, UINT device, UINT flags = 0, SIZE_T dedicated = 0) {
    DXGI_ADAPTER_DESC1 desc{};
    desc.VendorId = vendor;
    desc.DeviceId = device;
    desc.Flags = flags;
    desc.DedicatedVideoMemory = dedicated;
    return desc;
}

} // namespace

int main() {
    using pt::d3d12::IsSoftwareAdapter;

    // The Xbox Series S console GPU as DXGI describes it in Dev Mode: a hardware adapter with a
    // small dedicated pool. It must be selectable no matter which vendor id it reports.
    const DXGI_ADAPTER_DESC1 series_s_128mib = MakeAdapter(0x1002, 0x7360, 0, 128ull * 1024 * 1024);
    Check(!IsSoftwareAdapter(series_s_128mib), "Xbox Series S GPU (128 MiB dedicated, AMD ids) is selectable");

    const DXGI_ADAPTER_DESC1 microsoft_vendor_gpu = MakeAdapter(pt::d3d12::kMicrosoftVendorId, 0x0001, 0, 128ull * 1024 * 1024);
    Check(!IsSoftwareAdapter(microsoft_vendor_gpu), "a real GPU reporting vendor 0x1414 is not treated as WARP");

    Check(!IsSoftwareAdapter(MakeAdapter(0x10de, 0x2684, 0, 24ull * 1024 * 1024 * 1024)),
          "an NVIDIA desktop GPU is selectable");
    Check(!IsSoftwareAdapter(MakeAdapter(0x8086, 0x46a6, 0, 0)), "an integrated GPU with no dedicated memory is selectable");

    // WARP: the software flag and the exact Microsoft Basic Render Driver identity are skipped.
    Check(IsSoftwareAdapter(MakeAdapter(0x1414, 0x008c, DXGI_ADAPTER_FLAG_SOFTWARE)),
          "Microsoft Basic Render Driver (flagged) is skipped");
    Check(IsSoftwareAdapter(MakeAdapter(0x1414, 0x008c, 0)), "Microsoft Basic Render Driver (unflagged) is skipped");
    Check(IsSoftwareAdapter(MakeAdapter(0x1002, 0x7360, DXGI_ADAPTER_FLAG_SOFTWARE)), "any software-flagged adapter is skipped");
    // A 'Basic Display Adapter' style device id is not the render-only WARP identity.
    Check(!IsSoftwareAdapter(MakeAdapter(0x1414, 0x008d, 0)), "only the exact Basic Render Driver pair is skipped");

    if (failures == 0) {
        std::printf("ALL ADAPTER-SELECTION CHECKS PASSED\n");
        return 0;
    }
    std::printf("%d CHECK(S) FAILED\n", failures);
    return 1;
}

#else

#include <cstdio>

int main() {
    std::printf("d3d12_adapter_select_test: DXGI adapter identification is a Windows-only concern; nothing to test here.\n");
    return 0;
}

#endif
