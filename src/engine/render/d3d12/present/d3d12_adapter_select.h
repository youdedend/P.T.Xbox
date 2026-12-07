#pragma once

// Which DXGI adapter may host the DirectX 12 device (docs/XBOX_LANDMINES.md Rule 16).
//
// Desktop code used to reject every adapter whose VendorId is 0x1414 (Microsoft's vendor id)
// on the assumption that it is the Basic Render Driver. On Xbox the real console GPU can be
// reported under Microsoft's vendor id, so that filter rejected the only device and startup
// failed with "no hardware adapter has a DirectX 12 device at feature level 0xb000".
// Only WARP / the Basic Render Driver are skipped now: the software flag, or the exact
// Microsoft Basic Render Driver identity (vendor 0x1414, device 0x008c).
//
// There is deliberately no VRAM minimum: the Series S/X adapter reports ~128 MiB of
// DedicatedVideoMemory (UMA — the budget is SharedSystemMemory, unlocked by
// expandedResources), and a desktop-style threshold would skip it again.
//
// This header is standalone so tests/uwp_host can unit-test the rule on a Windows host
// without a GPU.

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <dxgi1_6.h>

namespace pt::d3d12 {

constexpr UINT kMicrosoftVendorId = 0x1414;
constexpr UINT kBasicRenderDriverDeviceId = 0x008c;

inline bool IsSoftwareAdapter(const DXGI_ADAPTER_DESC1& desc) {
    if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) {
        return true;
    }
    // WARP without the software flag is still never the console GPU.
    return desc.VendorId == kMicrosoftVendorId && desc.DeviceId == kBasicRenderDriverDeviceId;
}

} // namespace pt::d3d12

#endif
