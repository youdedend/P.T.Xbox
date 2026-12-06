#pragma once
// Zero-SDK Vulkan C type stubs for PT_NO_VULKAN builds (UWP / Xbox Series X|S).
// Exact numeric values match Vulkan 1.3 and src/engine/render/gpu/gpu_enums.h
// (verified by src/engine/render/gpu/gpu_vk_checks.cpp static_asserts).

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

#ifndef VK_WHOLE_SIZE
#define VK_WHOLE_SIZE (~0ULL)
#endif

#ifndef VK_REMAINING_MIP_LEVELS
#define VK_REMAINING_MIP_LEVELS (~0U)
#define VK_REMAINING_ARRAY_LAYERS (~0U)
#endif

using VkFlags = uint32_t;
using VkBool32 = uint32_t;
using VkDeviceSize = uint64_t;
using VkDeviceAddress = uint64_t;
using VkSampleMask = uint32_t;

using VkImageUsageFlags = VkFlags;
using VkImageAspectFlags = VkFlags;
using VkBufferUsageFlags = VkFlags;
using VkCullModeFlags = VkFlags;
using VkShaderStageFlags = VkFlags;
using VkColorComponentFlags = VkFlags;
using VkDescriptorBindingFlags = VkFlags;
using VkQueueFlags = VkFlags;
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
    VK_FORMAT_R8_UNORM = 9,
    VK_FORMAT_R8G8_UNORM = 16,
    VK_FORMAT_R8G8B8A8_UNORM = 37,
    VK_FORMAT_R8G8B8A8_UINT = 41,
    VK_FORMAT_R8G8B8A8_SRGB = 43,
    VK_FORMAT_B8G8R8A8_UNORM = 44,
    VK_FORMAT_B8G8R8A8_SRGB = 50,
    VK_FORMAT_A2B10G10R10_UNORM_PACK32 = 64,
    VK_FORMAT_R16_SFLOAT = 76,
    VK_FORMAT_R16G16_SFLOAT = 83,
    VK_FORMAT_R16G16B16A16_SFLOAT = 97,
    VK_FORMAT_R32_UINT = 98,
    VK_FORMAT_R32_SFLOAT = 100,
    VK_FORMAT_R32G32_SFLOAT = 103,
    VK_FORMAT_R32G32B32_SFLOAT = 106,
    VK_FORMAT_R32G32B32A32_SFLOAT = 109,
    VK_FORMAT_D32_SFLOAT = 126,
    VK_FORMAT_BC1_RGB_UNORM_BLOCK = 131,
    VK_FORMAT_BC1_RGB_SRGB_BLOCK = 132,
    VK_FORMAT_BC1_RGBA_UNORM_BLOCK = 133,
    VK_FORMAT_BC1_RGBA_SRGB_BLOCK = 134,
    VK_FORMAT_BC2_UNORM_BLOCK = 135,
    VK_FORMAT_BC2_SRGB_BLOCK = 136,
    VK_FORMAT_BC3_UNORM_BLOCK = 137,
    VK_FORMAT_BC3_SRGB_BLOCK = 138,
    VK_FORMAT_BC4_UNORM_BLOCK = 139,
    VK_FORMAT_BC4_SNORM_BLOCK = 140,
    VK_FORMAT_BC5_UNORM_BLOCK = 141,
    VK_FORMAT_BC5_SNORM_BLOCK = 142,
    VK_FORMAT_BC6H_UFLOAT_BLOCK = 143,
    VK_FORMAT_BC6H_SFLOAT_BLOCK = 144,
    VK_FORMAT_BC7_UNORM_BLOCK = 145,
    VK_FORMAT_BC7_SRGB_BLOCK = 146,
};

enum VkColorSpaceKHR : int32_t {
    VK_COLOR_SPACE_SRGB_NONLINEAR_KHR = 0,
    VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT = 1000104002,
    VK_COLOR_SPACE_HDR10_ST2084_EXT = 1000104008,
};

enum VkImageLayout : int32_t {
    VK_IMAGE_LAYOUT_UNDEFINED = 0,
    VK_IMAGE_LAYOUT_GENERAL = 1,
    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL = 2,
    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL = 3,
    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL = 4,
    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL = 5,
    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL = 6,
    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL = 7,
    VK_IMAGE_LAYOUT_PREINITIALIZED = 8,
    VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL = 1000241000,
    VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL = 1000241001,
    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR = 1000001002,
};

enum VkImageUsageFlagBits : uint32_t {
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT = 0x00000001,
    VK_IMAGE_USAGE_TRANSFER_DST_BIT = 0x00000002,
    VK_IMAGE_USAGE_SAMPLED_BIT = 0x00000004,
    VK_IMAGE_USAGE_STORAGE_BIT = 0x00000008,
    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT = 0x00000010,
    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT = 0x00000020,
};

enum VkBufferUsageFlagBits : uint32_t {
    VK_BUFFER_USAGE_TRANSFER_SRC_BIT = 0x00000001,
    VK_BUFFER_USAGE_TRANSFER_DST_BIT = 0x00000002,
    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT = 0x00000010,
    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT = 0x00000020,
    VK_BUFFER_USAGE_INDEX_BUFFER_BIT = 0x00000040,
    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT = 0x00000080,
    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT = 0x00020000,
    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR = 0x00080000,
    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR = 0x00100000,
};

enum VkImageAspectFlagBits : uint32_t {
    VK_IMAGE_ASPECT_COLOR_BIT = 0x00000001,
    VK_IMAGE_ASPECT_DEPTH_BIT = 0x00000002,
    VK_IMAGE_ASPECT_PLANE_0_BIT = 0x00000010,
};

enum VkShaderStageFlagBits : uint32_t {
    VK_SHADER_STAGE_VERTEX_BIT = 0x00000001,
    VK_SHADER_STAGE_FRAGMENT_BIT = 0x00000010,
    VK_SHADER_STAGE_COMPUTE_BIT = 0x00000020,
    VK_SHADER_STAGE_ALL = 0x7FFFFFFF,
};

enum VkDescriptorType : int32_t {
    VK_DESCRIPTOR_TYPE_SAMPLER = 0,
    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER = 1,
    VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE = 2,
    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE = 3,
    VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER = 6,
    VK_DESCRIPTOR_TYPE_STORAGE_BUFFER = 7,
    VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR = 1000150000,
};

enum VkDescriptorBindingFlagBits : uint32_t {
    VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT = 0x00000001,
    VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT = 0x00000002,
    VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT = 0x00000004,
};

enum VkCompareOp : int32_t {
    VK_COMPARE_OP_NEVER = 0,
    VK_COMPARE_OP_LESS = 1,
    VK_COMPARE_OP_EQUAL = 2,
    VK_COMPARE_OP_LESS_OR_EQUAL = 3,
    VK_COMPARE_OP_GREATER = 4,
    VK_COMPARE_OP_NOT_EQUAL = 5,
    VK_COMPARE_OP_GREATER_OR_EQUAL = 6,
    VK_COMPARE_OP_ALWAYS = 7,
};

enum VkCullModeFlagBits : uint32_t {
    VK_CULL_MODE_NONE = 0,
    VK_CULL_MODE_FRONT_BIT = 0x00000001,
    VK_CULL_MODE_BACK_BIT = 0x00000002,
};

enum VkFrontFace : int32_t {
    VK_FRONT_FACE_COUNTER_CLOCKWISE = 0,
    VK_FRONT_FACE_CLOCKWISE = 1,
};

enum VkFilter : int32_t {
    VK_FILTER_NEAREST = 0,
    VK_FILTER_LINEAR = 1,
};

enum VkSamplerMipmapMode : int32_t {
    VK_SAMPLER_MIPMAP_MODE_NEAREST = 0,
    VK_SAMPLER_MIPMAP_MODE_LINEAR = 1,
};

enum VkSamplerAddressMode : int32_t {
    VK_SAMPLER_ADDRESS_MODE_REPEAT = 0,
    VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT = 1,
    VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE = 2,
    VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER = 3,
};

enum VkBorderColor : int32_t {
    VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK = 0,
    VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK = 2,
    VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE = 4,
};

enum VkIndexType : int32_t {
    VK_INDEX_TYPE_UINT16 = 0,
    VK_INDEX_TYPE_UINT32 = 1,
};

enum VkPipelineBindPoint : int32_t {
    VK_PIPELINE_BIND_POINT_GRAPHICS = 0,
    VK_PIPELINE_BIND_POINT_COMPUTE = 1,
};

enum VkAttachmentLoadOp : int32_t {
    VK_ATTACHMENT_LOAD_OP_LOAD = 0,
    VK_ATTACHMENT_LOAD_OP_CLEAR = 1,
    VK_ATTACHMENT_LOAD_OP_DONT_CARE = 2,
};

enum VkAttachmentStoreOp : int32_t {
    VK_ATTACHMENT_STORE_OP_STORE = 0,
    VK_ATTACHMENT_STORE_OP_DONT_CARE = 1,
};

enum VkImageViewType : int32_t {
    VK_IMAGE_VIEW_TYPE_2D = 1,
    VK_IMAGE_VIEW_TYPE_3D = 2,
    VK_IMAGE_VIEW_TYPE_CUBE = 3,
    VK_IMAGE_VIEW_TYPE_2D_ARRAY = 5,
};

enum VkBlendFactor : int32_t {
    VK_BLEND_FACTOR_ZERO = 0,
    VK_BLEND_FACTOR_ONE = 1,
    VK_BLEND_FACTOR_SRC_COLOR = 2,
    VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR = 3,
    VK_BLEND_FACTOR_DST_COLOR = 4,
    VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR = 5,
    VK_BLEND_FACTOR_SRC_ALPHA = 6,
    VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA = 7,
    VK_BLEND_FACTOR_DST_ALPHA = 8,
    VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA = 9,
};

enum VkBlendOp : int32_t {
    VK_BLEND_OP_ADD = 0,
    VK_BLEND_OP_SUBTRACT = 1,
    VK_BLEND_OP_REVERSE_SUBTRACT = 2,
    VK_BLEND_OP_MIN = 3,
    VK_BLEND_OP_MAX = 4,
};

enum VkColorComponentFlagBits : uint32_t {
    VK_COLOR_COMPONENT_R_BIT = 0x00000001,
    VK_COLOR_COMPONENT_G_BIT = 0x00000002,
    VK_COLOR_COMPONENT_B_BIT = 0x00000004,
    VK_COLOR_COMPONENT_A_BIT = 0x00000008,
};

inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_NONE = 0ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT = 0x00000001ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT = 0x00000080ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT = 0x00000400ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT = 0x00000800ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_TRANSFER_BIT = 0x00001000ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT = 0x00002000ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_HOST_BIT = 0x00004000ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT = 0x00010000ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR = 0x02000000ULL;
inline constexpr VkPipelineStageFlags2 VK_PIPELINE_STAGE_2_COPY_BIT = 0x100000000ULL;

inline constexpr VkAccessFlags2 VK_ACCESS_2_NONE = 0ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_SHADER_READ_BIT = 0x00000020ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_SHADER_WRITE_BIT = 0x00000040ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT = 0x00000080ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT = 0x00000100ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_TRANSFER_READ_BIT = 0x00000800ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_TRANSFER_WRITE_BIT = 0x00001000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_HOST_READ_BIT = 0x00002000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_MEMORY_READ_BIT = 0x00008000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_MEMORY_WRITE_BIT = 0x00010000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR = 0x00200000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR = 0x00400000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT = 0x100000000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_SHADER_STORAGE_READ_BIT = 0x200000000ULL;
inline constexpr VkAccessFlags2 VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT = 0x400000000ULL;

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

union VkClearColorValue {
    float float32[4];
    int32_t int32[4];
    uint32_t uint32[4];
};

struct VkVertexInputAttributeDescription {
    uint32_t location = 0;
    uint32_t binding = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t offset = 0;
};

struct VkVertexInputBindingDescription {
    uint32_t binding = 0;
    uint32_t stride = 0;
    uint32_t inputRate = 0;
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
struct VkPhysicalDeviceFeatures;
struct VkPhysicalDeviceFeatures2;
struct VkPhysicalDeviceVulkan11Features;
struct VkPhysicalDeviceVulkan12Features;
struct VkPhysicalDeviceVulkan13Features;
struct VkPhysicalDeviceMutableDescriptorTypeFeaturesEXT;
struct VkPhysicalDevicePresentIdFeaturesKHR;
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
