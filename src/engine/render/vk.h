#pragma once

#ifdef PT_NO_VULKAN
#include "engine/render/vk_stub_types.h"
struct VmaAllocator_T;
using VmaAllocator = VmaAllocator_T*;
struct VmaAllocation_T;
using VmaAllocation = VmaAllocation_T*;
#else
#include <volk.h>
#include <vk_mem_alloc.h>
#endif

#include <cstdint>
#include <span>
#include <vector>

#include "engine/render/gpu/gpu_resources.h"

namespace pt::vk {

const char* ResultName(VkResult result);
bool Check(VkResult result, const char* what);

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent3D extent{};
    uint32_t mip_levels = 1;
    uint32_t layers = 1;
    VkImageUsageFlags usage = 0;

    operator gpu::ImageResource() const;
};

Image FromGpu(const gpu::ImageResource& image);

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

void ImageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                  VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkImageLayout old_layout,
                  VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access, VkImageLayout new_layout,
                  uint32_t mip_levels = VK_REMAINING_MIP_LEVELS, uint32_t layers = VK_REMAINING_ARRAY_LAYERS);

VkShaderModule LoadShaderModule(VkDevice device, const char* file_name);

#ifdef PT_NO_VULKAN
inline const char* ResultName(VkResult) { return "VK_NO_VULKAN"; }
inline bool Check(VkResult result, const char*) { return result == VK_SUCCESS; }
inline Image::operator gpu::ImageResource() const {
    gpu::ImageResource out{};
    out.extent = {extent.width, extent.height, extent.depth};
    out.mip_levels = mip_levels;
    out.layers = layers;
    out.usage = gpu::ImageUsageFlags(usage);
    return out;
}
inline Image FromGpu(const gpu::ImageResource& image) {
    Image out{};
    out.extent = {image.extent.width, image.extent.height, image.extent.depth};
    out.mip_levels = image.mip_levels;
    out.layers = image.layers;
    out.usage = image.usage.bits;
    return out;
}
#endif

}
