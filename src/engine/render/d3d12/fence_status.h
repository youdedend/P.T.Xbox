#pragma once

#include <cstdint>
#include <limits>

namespace pt::d3d12 {

// ID3D12Fence::GetCompletedValue returns UINT64_MAX when the device has been removed.
// That is a failure sentinel, not evidence that every queued GPU operation completed.
inline constexpr uint64_t kFenceDeviceRemoved = std::numeric_limits<uint64_t>::max();

constexpr bool FenceValueReached(uint64_t completed, uint64_t target) noexcept {
    return completed != kFenceDeviceRemoved && completed >= target;
}

constexpr bool FenceDeviceRemoved(uint64_t completed) noexcept {
    return completed == kFenceDeviceRemoved;
}

} // namespace pt::d3d12
