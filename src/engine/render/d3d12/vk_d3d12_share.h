#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "engine/render/upscale/frame_generation.h"

namespace pt {

#ifdef PT_NO_VULKAN
inline std::unique_ptr<FrameGeneration> CreateXefgFrameGeneration(vk::Context&) { return nullptr; }
inline std::vector<const char*> XefgDeviceExtensions() { return {}; }
constexpr uint32_t kXefgMinWindowsBuild = 19043;
inline bool XefgWindowsBuildSupported(uint32_t build) { return build >= kXefgMinWindowsBuild; }
inline uint32_t XefgDxgiFormat(VkFormat) { return 0; }
inline const char* XefgNoteKey(const std::string&) { return "pc_note_xefg_missing"; }
struct XefgMatrices {
    float view[16]{};
    float projection[16]{};
};
inline XefgMatrices XefgCameraMatrices(const FrameGenPrepare&) { return {}; }
#else
std::unique_ptr<FrameGeneration> CreateXefgFrameGeneration(vk::Context& ctx);

std::vector<const char*> XefgDeviceExtensions();

constexpr uint32_t kXefgMinWindowsBuild = 19043;
inline bool XefgWindowsBuildSupported(uint32_t build) {
    return build >= kXefgMinWindowsBuild;
}

uint32_t XefgDxgiFormat(VkFormat format);

const char* XefgNoteKey(const std::string& reason);

struct XefgMatrices {
    float view[16];
    float projection[16];
};
XefgMatrices XefgCameraMatrices(const FrameGenPrepare& p);
#endif

}
