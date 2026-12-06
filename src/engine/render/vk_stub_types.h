#pragma once
// Zero-SDK Vulkan C type stubs for PT_NO_VULKAN builds (UWP / Xbox Series X|S).
// Allows engine headers that mention Vulkan handle/extent types to compile cleanly
// without any Vulkan SDK or <vulkan/vulkan_core.h> installed on the build host.

#include <cstddef>
#include <cstdint>

#ifndef VK_NULL_HANDLE
#define VK_NULL_HANDLE nullptr
#endif

#ifndef VK_UUID_SIZE
#define VK_UUID_SIZE 16U
#endif

#ifndef VK_TRUE
#define VK_TRUE 1U
#define VK_FALSE 0U
#endif

#ifndef VK_REMAINING_MIP_LEVELS
#define VK_REMAINING_MIP_LEVELS (~0U)
#define VK_REMAINING_ARRAY_LAYERS (~0U)
#endif

using VkFlags = uint32_t;
using VkBool32 = uint32_t;
using VkDeviceSize = uint64_t;
using VkSampleMask = uint32_t;

using VkImageUsageFlags = VkFlags;
using VkImageAspectFlags = VkFlags;
using VkBufferUsageFlags = VkFlags;
using VkCullModeFlags = VkFlags;
using VkShaderStageFlags = VkFlags;
using VkPipelineStageFlags2 = uint64_t;
using VkAccessFlags2 = uint64_t;

enum VkResult : int32_t {
    VK_SUCCESS = 0,
    VK_NOT_READY = 1,
    VK_TIMEOUT = 2,
    VK_SUBOPTIMAL_KHR = 1000001003,
    VK_ERROR_OUT_OF_HOST_MEMORY = -1,
    VK_ERROR_OUT_OF_DEVICE_MEMORY = -2,
    VK_ERROR_INITIALIZATION_FAILED = -3,
    VK_ERROR_DEVICE_LOST = -4,
    VK_ERROR_LAYER_NOT_PRESENT = -6,
    VK_ERROR_EXTENSION_NOT_PRESENT = -7,
    VK_ERROR_FEATURE_NOT_PRESENT = -8,
    VK_ERROR_INCOMPATIBLE_DRIVER = -9,
    VK_ERROR_OUT_OF_DATE_KHR = -1000001004,
    VK_ERROR_SURFACE_LOST_KHR = -1000000000,
};

enum VkFormat : int32_t {
    VK_FORMAT_UNDEFINED = 0,
    VK_FORMAT_R8G8B8A8_UNORM = 37,
    VK_FORMAT_R8G8B8A8_SRGB = 43,
    VK_FORMAT_B8G8R8A8_UNORM = 44,
    VK_FORMAT_B8G8R8A8_SRGB = 50,
    VK_FORMAT_A2B10G10R10_UNORM_PACK32 = 64,
    VK_FORMAT_R16G16B16A16_SFLOAT = 97,
};

enum VkColorSpaceKHR : int32_t {
    VK_COLOR_SPACE_SRGB_NONLINEAR_KHR = 0,
    VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT = 1000104002,
    VK_COLOR_SPACE_HDR10_ST2084_EXT = 1000104008,
};

enum VkImageLayout : int32_t {
    VK_IMAGE_LAYOUT_UNDEFINED = 0,
    VK_IMAGE_LAYOUT_GENERAL = 1,
    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL = 5,
    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR = 1000001002,
};

enum VkImageAspectFlagBits : uint32_t {
    VK_IMAGE_ASPECT_COLOR_BIT = 0x00000001,
    VK_IMAGE_ASPECT_DEPTH_BIT = 0x00000002,
};

enum VkCompareOp : int32_t {
    VK_COMPARE_OP_NEVER = 0,
};

enum VkFrontFace : int32_t {
    VK_FRONT_FACE_COUNTER_CLOCKWISE = 0,
};

enum VkDescriptorType : int32_t {
    VK_DESCRIPTOR_TYPE_SAMPLER = 0,
};

enum VkIndexType : int32_t {
    VK_INDEX_TYPE_UINT16 = 0,
    VK_INDEX_TYPE_UINT32 = 1,
};

struct VkExtent2D {
    uint32_t width = 0;
    uint32_t height = 0;
};

struct VkExtent3D {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 0;
};

struct VkOffset2D {
    int32_t x = 0;
    int32_t y = 0;
};

struct VkRect2D {
    VkOffset2D offset{};
    VkExtent2D extent{};
};

struct VkSurfaceFormatKHR {
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
};

struct VkPhysicalDeviceProperties {
    uint32_t apiVersion = 0;
    uint32_t driverVersion = 0;
    uint32_t vendorID = 0;
    uint32_t deviceID = 0;
    uint32_t deviceType = 0;
    char deviceName[256]{};
    uint8_t pipelineCacheUUID[VK_UUID_SIZE]{};
};

struct VkExtensionProperties {
    char extensionName[256]{};
    uint32_t specVersion = 0;
};

#define PT_VK_DEFINE_HANDLE(name) struct name##_T; using name = name##_T*;

PT_VK_DEFINE_HANDLE(VkInstance)
PT_VK_DEFINE_HANDLE(VkPhysicalDevice)
PT_VK_DEFINE_HANDLE(VkDevice)
PT_VK_DEFINE_HANDLE(VkQueue)
PT_VK_DEFINE_HANDLE(VkCommandBuffer)
PT_VK_DEFINE_HANDLE(VkCommandPool)
PT_VK_DEFINE_HANDLE(VkFence)
PT_VK_DEFINE_HANDLE(VkSemaphore)
PT_VK_DEFINE_HANDLE(VkBuffer)
PT_VK_DEFINE_HANDLE(VkImage)
PT_VK_DEFINE_HANDLE(VkImageView)
PT_VK_DEFINE_HANDLE(VkShaderModule)
PT_VK_DEFINE_HANDLE(VkPipelineCache)
PT_VK_DEFINE_HANDLE(VkPipelineLayout)
PT_VK_DEFINE_HANDLE(VkPipeline)
PT_VK_DEFINE_HANDLE(VkDescriptorSetLayout)
PT_VK_DEFINE_HANDLE(VkSampler)
PT_VK_DEFINE_HANDLE(VkDescriptorPool)
PT_VK_DEFINE_HANDLE(VkDescriptorSet)
PT_VK_DEFINE_HANDLE(VkQueryPool)
PT_VK_DEFINE_HANDLE(VkSurfaceKHR)
PT_VK_DEFINE_HANDLE(VkSwapchainKHR)
PT_VK_DEFINE_HANDLE(VkDebugUtilsMessengerEXT)
PT_VK_DEFINE_HANDLE(VkAccelerationStructureKHR)

#undef PT_VK_DEFINE_HANDLE

struct VkInstanceCreateInfo;
struct VkDeviceCreateInfo;
struct VkDeviceQueueCreateInfo;
struct VkPhysicalDeviceFeatures2;
struct VkSwapchainCreateInfoKHR;
struct VkPresentInfoKHR;
struct VkGraphicsPipelineCreateInfo;
struct VkComputePipelineCreateInfo;
struct VkAllocationCallbacks;
struct VkBufferCopy;
struct VkBufferImageCopy;
struct VkImageBlit;
struct VkImageCopy;
struct VkDependencyInfo;

using PFN_vkVoidFunction = void (*)();
using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction (*)(VkInstance, const char*);
