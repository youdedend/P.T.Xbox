#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pt::vk {

constexpr uint32_t kIntelVendorId = 0x8086;
constexpr uint32_t kIntelFirstGoodDriver = (101u << 14) | 2145u;

struct WindowsDriverVersion {
    uint16_t field[4] = {};
    bool valid = false;
};

#ifdef PT_NO_VULKAN
inline std::string IntelWindowsDriverName(uint32_t) { return {}; }
inline std::string WindowsDriverName(const WindowsDriverVersion&) { return {}; }
#ifdef _WIN32
inline WindowsDriverVersion DxgiDriverVersion(const uint8_t (&)[8]) { return {}; }
struct DxgiAdapter {
    uint8_t luid[8] = {};
    uint32_t vendor_id = 0;
    std::string name;
};
inline std::vector<DxgiAdapter> DxgiHardwareAdapters() { return {}; }
#endif
inline bool IntelDriverCrashesFirstFrame(uint32_t, uint32_t, bool, const WindowsDriverVersion& = {}) { return false; }
#else
std::string IntelWindowsDriverName(uint32_t driver_version);
std::string WindowsDriverName(const WindowsDriverVersion& version);
#ifdef _WIN32
WindowsDriverVersion DxgiDriverVersion(const uint8_t (&luid)[8]);
struct DxgiAdapter {
    uint8_t luid[8] = {};
    uint32_t vendor_id = 0;
    std::string name;
};
std::vector<DxgiAdapter> DxgiHardwareAdapters();
#endif

bool IntelDriverCrashesFirstFrame(uint32_t vendor_id, uint32_t driver_version, bool windows, const WindowsDriverVersion& dxgi = {});
#endif

}
