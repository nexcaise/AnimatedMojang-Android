#include "scene/CaveVulkan.h"
#include "scene/CaveVulkanShaders.h"

#define VK_NO_PROTOTYPES 1
#ifndef AM_VK_HOST_TEST
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR 1
#endif
#endif
#include <vulkan/vulkan.h>

#ifndef AM_VK_HOST_TEST
#include <android/hardware_buffer.h>
#endif

#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <cstring>

namespace animated_mojang::scene {

namespace {

// Everything is loaded at runtime (dlopen + vkGetInstanceProcAddr): a device without libvulkan.so, or
// with a driver that lacks a function, simply ends up on the OpenGL ES path instead of failing to load.
#define AM_VK_INSTANCE_FUNCS(X)                      \
    X(vkDestroyInstance)                             \
    X(vkEnumeratePhysicalDevices)                    \
    X(vkGetPhysicalDeviceProperties)                 \
    X(vkGetPhysicalDeviceQueueFamilyProperties)      \
    X(vkGetPhysicalDeviceMemoryProperties)           \
    X(vkGetPhysicalDeviceFormatProperties)           \
    X(vkEnumerateDeviceExtensionProperties)          \
    X(vkGetPhysicalDeviceImageFormatProperties2)     \
    X(vkCreateDevice)                                \
    X(vkGetDeviceProcAddr)

#define AM_VK_DEVICE_FUNCS(X)                        \
    X(vkDestroyDevice)                               \
    X(vkGetDeviceQueue)                              \
    X(vkDeviceWaitIdle)                              \
    X(vkCreateCommandPool)                           \
    X(vkDestroyCommandPool)                          \
    X(vkAllocateCommandBuffers)                      \
    X(vkBeginCommandBuffer)                          \
    X(vkEndCommandBuffer)                            \
    X(vkResetCommandBuffer)                          \
    X(vkQueueSubmit)                                 \
    X(vkCreateFence)                                 \
    X(vkDestroyFence)                                \
    X(vkWaitForFences)                               \
    X(vkResetFences)                                 \
    X(vkCreateBuffer)                                \
    X(vkDestroyBuffer)                               \
    X(vkGetBufferMemoryRequirements)                 \
    X(vkAllocateMemory)                              \
    X(vkFreeMemory)                                  \
    X(vkBindBufferMemory)                            \
    X(vkMapMemory)                                   \
    X(vkUnmapMemory)                                 \
    X(vkCreateImage)                                 \
    X(vkDestroyImage)                                \
    X(vkGetImageMemoryRequirements)                  \
    X(vkBindImageMemory)                             \
    X(vkCreateImageView)                             \
    X(vkDestroyImageView)                            \
    X(vkCreateSampler)                               \
    X(vkDestroySampler)                              \
    X(vkCreateRenderPass)                            \
    X(vkDestroyRenderPass)                           \
    X(vkCreateFramebuffer)                           \
    X(vkDestroyFramebuffer)                          \
    X(vkCreateShaderModule)                          \
    X(vkDestroyShaderModule)                         \
    X(vkCreateDescriptorSetLayout)                   \
    X(vkDestroyDescriptorSetLayout)                  \
    X(vkCreateDescriptorPool)                        \
    X(vkDestroyDescriptorPool)                       \
    X(vkAllocateDescriptorSets)                      \
    X(vkUpdateDescriptorSets)                        \
    X(vkCreatePipelineLayout)                        \
    X(vkDestroyPipelineLayout)                       \
    X(vkCreateGraphicsPipelines)                     \
    X(vkDestroyPipeline)                             \
    X(vkCmdPipelineBarrier)                          \
    X(vkCmdCopyBuffer)                               \
    X(vkCmdCopyBufferToImage)                        \
    X(vkCmdCopyImageToBuffer)                        \
    X(vkCmdBeginRenderPass)                          \
    X(vkCmdEndRenderPass)                            \
    X(vkCmdBindPipeline)                             \
    X(vkCmdBindDescriptorSets)                       \
    X(vkCmdBindVertexBuffers)                        \
    X(vkCmdBindIndexBuffer)                          \
    X(vkCmdPushConstants)                            \
    X(vkCmdSetViewport)                              \
    X(vkCmdSetScissor)                               \
    X(vkCmdDrawIndexed)                              \
    X(vkCmdDraw)

struct Fns {
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
    PFN_vkCreateInstance vkCreateInstance = nullptr;
    PFN_vkEnumerateInstanceVersion vkEnumerateInstanceVersion = nullptr;
#define X(n) PFN_##n n = nullptr;
    AM_VK_INSTANCE_FUNCS(X)
    AM_VK_DEVICE_FUNCS(X)
#undef X
#ifndef AM_VK_HOST_TEST
    PFN_vkGetAndroidHardwareBufferPropertiesANDROID vkGetAndroidHardwareBufferPropertiesANDROID = nullptr;
#endif
};

constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr std::uint64_t kFenceTimeoutNs = 1'000'000'000ull; // a frame that takes > 1 s means a hung GPU

bool fail(std::string& out, std::string message) {
    out = std::move(message);
    return false;
}

std::string vkText(char const* what, VkResult r) {
    return std::string(what) + " failed (VkResult " + std::to_string(static_cast<int>(r)) + ")";
}

} // namespace

// ================================================================================================
struct CaveVulkan::Impl {
    void* lib = nullptr;
    Fns f;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t family = 0;
    VkPhysicalDeviceMemoryProperties memProps{};
    std::string deviceName;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT;

    // static objects
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout pipeLayout = VK_NULL_HANDLE;
    VkPipeline pipeOpaque = VK_NULL_HANDLE;
    VkPipeline pipeCutout = VK_NULL_HANDLE;
    VkPipeline pipeParticle = VK_NULL_HANDLE;
    VkBuffer particleBuf = VK_NULL_HANDLE;
    VkDeviceMemory particleMem = VK_NULL_HANDLE;
    void* particlePtr = nullptr;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet descSet = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;

    // mesh + atlas
    VkBuffer vbo = VK_NULL_HANDLE, ibo = VK_NULL_HANDLE;
    VkDeviceMemory vboMem = VK_NULL_HANDLE, iboMem = VK_NULL_HANDLE;
    VkImage atlas = VK_NULL_HANDLE;
    VkDeviceMemory atlasMem = VK_NULL_HANDLE;
    VkImageView atlasView = VK_NULL_HANDLE;
    VkIndexType indexType = VK_INDEX_TYPE_UINT16;
    std::uint32_t opaqueIndexCount = 0, cutoutIndexCount = 0;

    // shared target (recreated when the viewport size changes)
    int tw = 0, th = 0;
    std::uint64_t generation = 0;
    VkImage tImage = VK_NULL_HANDLE;
    VkDeviceMemory tMem = VK_NULL_HANDLE;
    VkImageView tView = VK_NULL_HANDLE;
    VkImage dImage = VK_NULL_HANDLE;
    VkDeviceMemory dMem = VK_NULL_HANDLE;
    VkImageView dView = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
#ifndef AM_VK_HOST_TEST
    AHardwareBuffer* ahb = nullptr;
    int (*ahbAllocate)(AHardwareBuffer_Desc const*, AHardwareBuffer**) = nullptr;
    void (*ahbRelease)(AHardwareBuffer*) = nullptr;
#else
    VkBuffer readBuf = VK_NULL_HANDLE;
    VkDeviceMemory readMem = VK_NULL_HANDLE;
    void* readPtr = nullptr;
#endif

    bool deviceFnsReady = false; // every device function was loaded, the full teardown is safe

    ~Impl() { destroyAll(); }

    // ---- loader / instance -------------------------------------------------------------------
    bool loadLoader(std::string& why) {
        for (char const* name : {"libvulkan.so", "libvulkan.so.1"}) {
            lib = dlopen(name, RTLD_NOW | RTLD_LOCAL);
            if (lib) break;
        }
        if (!lib) return fail(why, "libvulkan.so could not be loaded (no Vulkan runtime on this device)");
        f.vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
        if (!f.vkGetInstanceProcAddr) return fail(why, "vkGetInstanceProcAddr is missing");
        f.vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(f.vkGetInstanceProcAddr(nullptr, "vkCreateInstance"));
        f.vkEnumerateInstanceVersion = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
            f.vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion"));
        if (!f.vkCreateInstance) return fail(why, "vkCreateInstance is missing");
        if (!f.vkEnumerateInstanceVersion) return fail(why, "Vulkan loader is older than 1.1");
        std::uint32_t version = 0;
        if (f.vkEnumerateInstanceVersion(&version) != VK_SUCCESS || version < VK_API_VERSION_1_1)
            return fail(why, "Vulkan instance version is older than 1.1");
        return true;
    }

    bool createInstance(std::string& why) {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "AnimatedMojang";
        app.applicationVersion = 1;
        app.pEngineName = "AnimatedMojang";
        app.engineVersion = 1;
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        VkResult r = f.vkCreateInstance(&ci, nullptr, &instance);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateInstance", r));
#define X(n)                                                                                       \
    f.n = reinterpret_cast<PFN_##n>(f.vkGetInstanceProcAddr(instance, #n));                        \
    if (!f.n) return fail(why, "instance function " #n " is missing");
        AM_VK_INSTANCE_FUNCS(X)
#undef X
        return true;
    }

    // ---- physical device ---------------------------------------------------------------------
    std::uint32_t findMemoryType(std::uint32_t bits, VkMemoryPropertyFlags want) const {
        for (std::uint32_t i = 0; i < memProps.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & want) == want) return i;
        return UINT32_MAX;
    }

    bool checkDevice(VkPhysicalDevice d, std::string& why) {
        VkPhysicalDeviceProperties props{};
        f.vkGetPhysicalDeviceProperties(d, &props);
        std::string const name = props.deviceName;
        if (props.apiVersion < VK_API_VERSION_1_1) return fail(why, name + ": Vulkan < 1.1");

        std::uint32_t n = 0;
        f.vkEnumerateDeviceExtensionProperties(d, nullptr, &n, nullptr);
        std::vector<VkExtensionProperties> exts(n);
        f.vkEnumerateDeviceExtensionProperties(d, nullptr, &n, exts.data());
        auto has = [&](char const* e) {
            return std::any_of(exts.begin(), exts.end(), [&](auto const& x) { return std::strcmp(x.extensionName, e) == 0; });
        };
#ifndef AM_VK_HOST_TEST
        if (!has(VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME))
            return fail(why, name + ": VK_ANDROID_external_memory_android_hardware_buffer missing");
        if (!has(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME))
            return fail(why, name + ": VK_EXT_queue_family_foreign missing");
#else
        (void)has;
#endif

        std::uint32_t qn = 0;
        f.vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qs(qn);
        f.vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qs.data());
        std::uint32_t fam = UINT32_MAX;
        for (std::uint32_t i = 0; i < qn; ++i)
            if (qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { fam = i; break; }
        if (fam == UINT32_MAX) return fail(why, name + ": no graphics queue");

        VkFormatProperties colorProps{};
        f.vkGetPhysicalDeviceFormatProperties(d, kColorFormat, &colorProps);
        auto const needColor = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT
                             | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if ((colorProps.optimalTilingFeatures & needColor) != needColor)
            return fail(why, name + ": RGBA8 lacks attachment/blend/sampling support");

        VkFormat chosen = VK_FORMAT_UNDEFINED;
        for (VkFormat candidate : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM}) {
            VkFormatProperties dp{};
            f.vkGetPhysicalDeviceFormatProperties(d, candidate, &dp);
            if (dp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) { chosen = candidate; break; }
        }
        if (chosen == VK_FORMAT_UNDEFINED) return fail(why, name + ": no depth format");

#ifndef AM_VK_HOST_TEST
        VkPhysicalDeviceExternalImageFormatInfo extInfo{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
        extInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
        VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
        info.pNext = &extInfo;
        info.format = kColorFormat;
        info.type = VK_IMAGE_TYPE_2D;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        VkExternalImageFormatProperties extOut{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
        VkImageFormatProperties2 out{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
        out.pNext = &extOut;
        VkResult r = f.vkGetPhysicalDeviceImageFormatProperties2(d, &info, &out);
        if (r != VK_SUCCESS
            || !(extOut.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT))
            return fail(why, name + ": cannot import AHardwareBuffer as a color attachment");
#endif
        phys = d;
        family = fam;
        depthFormat = chosen;
        depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT;
        if (chosen == VK_FORMAT_D24_UNORM_S8_UINT) depthAspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
        deviceName = name;
        return true;
    }

    bool pickDevice(std::string& why) {
        std::uint32_t n = 0;
        f.vkEnumeratePhysicalDevices(instance, &n, nullptr);
        if (n == 0) return fail(why, "no Vulkan physical device");
        std::vector<VkPhysicalDevice> devices(n);
        f.vkEnumeratePhysicalDevices(instance, &n, devices.data());
        std::string reasons;
        for (auto d : devices) {
            std::string r;
            if (checkDevice(d, r)) {
                f.vkGetPhysicalDeviceMemoryProperties(phys, &memProps);
                return true;
            }
            reasons += (reasons.empty() ? "" : "; ") + r;
        }
        return fail(why, "no suitable Vulkan device (" + reasons + ")");
    }

    bool createDevice(std::string& why) {
        float const priority = 1.f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = family;
        q.queueCount = 1;
        q.pQueuePriorities = &priority;
        std::vector<char const*> exts;
#ifndef AM_VK_HOST_TEST
        exts.push_back(VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME);
        exts.push_back(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME);
#endif
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.queueCreateInfoCount = 1;
        ci.pQueueCreateInfos = &q;
        ci.enabledExtensionCount = static_cast<std::uint32_t>(exts.size());
        ci.ppEnabledExtensionNames = exts.empty() ? nullptr : exts.data();
        VkResult r = f.vkCreateDevice(phys, &ci, nullptr, &device);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateDevice", r));
#define X(n)                                                                                       \
    f.n = reinterpret_cast<PFN_##n>(f.vkGetDeviceProcAddr(device, #n));                            \
    if (!f.n) return fail(why, "device function " #n " is missing");
        AM_VK_DEVICE_FUNCS(X)
#undef X
        deviceFnsReady = true;
#ifndef AM_VK_HOST_TEST
        f.vkGetAndroidHardwareBufferPropertiesANDROID = reinterpret_cast<PFN_vkGetAndroidHardwareBufferPropertiesANDROID>(
            f.vkGetDeviceProcAddr(device, "vkGetAndroidHardwareBufferPropertiesANDROID"));
        if (!f.vkGetAndroidHardwareBufferPropertiesANDROID)
            return fail(why, "vkGetAndroidHardwareBufferPropertiesANDROID is missing");
        void* nw = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
        if (!nw) return fail(why, "libnativewindow.so (AHardwareBuffer) is not available");
        ahbAllocate = reinterpret_cast<decltype(ahbAllocate)>(dlsym(nw, "AHardwareBuffer_allocate"));
        ahbRelease = reinterpret_cast<decltype(ahbRelease)>(dlsym(nw, "AHardwareBuffer_release"));
        if (!ahbAllocate || !ahbRelease) return fail(why, "AHardwareBuffer_allocate/release are missing");
#endif
        f.vkGetDeviceQueue(device, family, 0, &queue);
        return true;
    }

    // ---- small helpers -----------------------------------------------------------------------
    bool makeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VkBuffer& buffer,
                    VkDeviceMemory& memory, std::string& why) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = size;
        bi.usage = usage;
        bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkResult r = f.vkCreateBuffer(device, &bi, nullptr, &buffer);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateBuffer", r));
        VkMemoryRequirements req{};
        f.vkGetBufferMemoryRequirements(device, buffer, &req);
        std::uint32_t type = findMemoryType(req.memoryTypeBits, props);
        if (type == UINT32_MAX) return fail(why, "no matching memory type for a buffer");
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = type;
        r = f.vkAllocateMemory(device, &ai, nullptr, &memory);
        if (r != VK_SUCCESS) return fail(why, vkText("vkAllocateMemory(buffer)", r));
        r = f.vkBindBufferMemory(device, buffer, memory, 0);
        if (r != VK_SUCCESS) return fail(why, vkText("vkBindBufferMemory", r));
        return true;
    }

    bool makeImage(std::uint32_t w, std::uint32_t h, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                   VkImage& image, VkDeviceMemory& memory, VkImageView& view, std::string& why) {
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = format;
        ii.extent = {w, h, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkResult r = f.vkCreateImage(device, &ii, nullptr, &image);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateImage", r));
        VkMemoryRequirements req{};
        f.vkGetImageMemoryRequirements(device, image, &req);
        std::uint32_t type = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (type == UINT32_MAX) type = findMemoryType(req.memoryTypeBits, 0);
        if (type == UINT32_MAX) return fail(why, "no matching memory type for an image");
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = type;
        r = f.vkAllocateMemory(device, &ai, nullptr, &memory);
        if (r != VK_SUCCESS) return fail(why, vkText("vkAllocateMemory(image)", r));
        r = f.vkBindImageMemory(device, image, memory, 0);
        if (r != VK_SUCCESS) return fail(why, vkText("vkBindImageMemory", r));
        return makeView(image, format, aspect, view, why);
    }

    bool makeView(VkImage image, VkFormat format, VkImageAspectFlags aspect, VkImageView& view, std::string& why) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = {aspect, 0, 1, 0, 1};
        VkResult r = f.vkCreateImageView(device, &vi, nullptr, &view);
        return r == VK_SUCCESS ? true : fail(why, vkText("vkCreateImageView", r));
    }

    bool submitAndWait(std::string& why) {
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        VkResult r = f.vkQueueSubmit(queue, 1, &si, fence);
        if (r != VK_SUCCESS) return fail(why, vkText("vkQueueSubmit", r));
        r = f.vkWaitForFences(device, 1, &fence, VK_TRUE, kFenceTimeoutNs);
        if (r != VK_SUCCESS) return fail(why, vkText("vkWaitForFences", r));
        r = f.vkResetFences(device, 1, &fence);
        return r == VK_SUCCESS ? true : fail(why, vkText("vkResetFences", r));
    }

    bool beginCmd(std::string& why) {
        VkResult r = f.vkResetCommandBuffer(cmd, 0);
        if (r != VK_SUCCESS) return fail(why, vkText("vkResetCommandBuffer", r));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        r = f.vkBeginCommandBuffer(cmd, &bi);
        return r == VK_SUCCESS ? true : fail(why, vkText("vkBeginCommandBuffer", r));
    }

    // ---- static objects: render pass, pipelines, descriptors, command buffer ------------------
    VkShaderModule makeShader(std::uint32_t const* code, std::size_t bytes, std::string& why) {
        VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        si.codeSize = bytes;
        si.pCode = code;
        VkShaderModule m = VK_NULL_HANDLE;
        VkResult r = f.vkCreateShaderModule(device, &si, nullptr, &m);
        if (r != VK_SUCCESS) fail(why, vkText("vkCreateShaderModule", r));
        return m;
    }

    bool createStaticObjects(std::string& why) {
        VkResult r;
        // render pass: color (cleared, kept) + depth (cleared, discarded)
        std::array<VkAttachmentDescription, 2> att{};
        att[0].format = kColorFormat;
        att[0].samples = VK_SAMPLE_COUNT_1_BIT;
        att[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        att[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att[1].format = depthFormat;
        att[1].samples = VK_SAMPLE_COUNT_1_BIT;
        att[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        att[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;
        sub.pDepthStencilAttachment = &depthRef;
        std::array<VkSubpassDependency, 2> dep{};
        dep[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        dep[0].dstSubpass = 0;
        dep[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT
                            | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
        dep[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT
                            | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dep[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
                             | VK_ACCESS_TRANSFER_READ_BIT;
        dep[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dep[1].srcSubpass = 0;
        dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep[1].dstStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep[1].dstAccessMask = 0;
        VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rp.attachmentCount = 2;
        rp.pAttachments = att.data();
        rp.subpassCount = 1;
        rp.pSubpasses = &sub;
        rp.dependencyCount = 2;
        rp.pDependencies = dep.data();
        r = f.vkCreateRenderPass(device, &rp, nullptr, &renderPass);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateRenderPass", r));

        // atlas sampler: NEAREST + REPEAT like the OpenGL ES path
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = VK_FILTER_NEAREST;
        sci.minFilter = VK_FILTER_NEAREST;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sci.maxLod = 0.f;
        sci.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
        r = f.vkCreateSampler(device, &sci, nullptr, &sampler);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateSampler", r));

        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dli.bindingCount = 1;
        dli.pBindings = &binding;
        r = f.vkCreateDescriptorSetLayout(device, &dli, nullptr, &setLayout);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateDescriptorSetLayout", r));

        VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 1;
        dpi.poolSizeCount = 1;
        dpi.pPoolSizes = &poolSize;
        r = f.vkCreateDescriptorPool(device, &dpi, nullptr, &descPool);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateDescriptorPool", r));
        VkDescriptorSetAllocateInfo dsi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dsi.descriptorPool = descPool;
        dsi.descriptorSetCount = 1;
        dsi.pSetLayouts = &setLayout;
        r = f.vkAllocateDescriptorSets(device, &dsi, &descSet);
        if (r != VK_SUCCESS) return fail(why, vkText("vkAllocateDescriptorSets", r));

        VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 17};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1;
        pli.pSetLayouts = &setLayout;
        pli.pushConstantRangeCount = 1;
        pli.pPushConstantRanges = &push;
        r = f.vkCreatePipelineLayout(device, &pli, nullptr, &pipeLayout);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreatePipelineLayout", r));

        // pipelines
        VkShaderModule vs = makeShader(vkshaders::kCaveVertSpv, vkshaders::kCaveVertSpvSize, why);
        VkShaderModule fsOpaque = vs ? makeShader(vkshaders::kCaveFragOpaqueSpv, vkshaders::kCaveFragOpaqueSpvSize, why) : VK_NULL_HANDLE;
        VkShaderModule fsCutout = fsOpaque ? makeShader(vkshaders::kCaveFragCutoutSpv, vkshaders::kCaveFragCutoutSpvSize, why) : VK_NULL_HANDLE;
        VkShaderModule vsParticle = fsCutout ? makeShader(vkshaders::kCaveVertParticleSpv, vkshaders::kCaveVertParticleSpvSize, why) : VK_NULL_HANDLE;
        VkShaderModule fsParticle = vsParticle ? makeShader(vkshaders::kCaveFragParticleSpv, vkshaders::kCaveFragParticleSpvSize, why) : VK_NULL_HANDLE;
        bool ok = vs && fsOpaque && fsCutout && vsParticle && fsParticle;
        if (ok)
            ok = makePipeline(vs, fsOpaque, false, true, pipeOpaque, why) && makePipeline(vs, fsCutout, true, true, pipeCutout, why)
              && makePipeline(vsParticle, fsParticle, true, false, pipeParticle, why);
        for (VkShaderModule m : {vs, fsOpaque, fsCutout, vsParticle, fsParticle})
            if (m) f.vkDestroyShaderModule(device, m, nullptr);
        if (!ok) return false;
        if (!makeBuffer(sizeof(CaveGpuVertex) * kMaxParticleVertices, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, particleBuf, particleMem, why))
            return false;
        r = f.vkMapMemory(device, particleMem, 0, VK_WHOLE_SIZE, 0, &particlePtr);
        if (r != VK_SUCCESS) return fail(why, vkText("vkMapMemory(particles)", r));

        VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpi.queueFamilyIndex = family;
        r = f.vkCreateCommandPool(device, &cpi, nullptr, &cmdPool);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateCommandPool", r));
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = cmdPool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        r = f.vkAllocateCommandBuffers(device, &cai, &cmd);
        if (r != VK_SUCCESS) return fail(why, vkText("vkAllocateCommandBuffers", r));
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        r = f.vkCreateFence(device, &fci, nullptr, &fence);
        return r == VK_SUCCESS ? true : fail(why, vkText("vkCreateFence", r));
    }

    bool makePipeline(VkShaderModule vs, VkShaderModule fs, bool blend, bool depth, VkPipeline& out, std::string& why) {
        std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";

        VkVertexInputBindingDescription bind{0, sizeof(CaveGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription, 3> attrs{{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R8G8B8A8_UNORM, 12},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, 16},
        }};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &bind;
        vi.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attrs.size());
        vi.pVertexAttributeDescriptions = attrs.data();

        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE; // the OpenGL ES path disables culling too
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.f;

        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = depth ? VK_TRUE : VK_FALSE; // particles are occluded on the CPU, like on Windows
        ds.depthWriteEnable = depth ? VK_TRUE : VK_FALSE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT
                           | VK_COLOR_COMPONENT_A_BIT;
        if (blend) {
            // The target starts transparent, so keep it premultiplied: color blends as src.a, alpha accumulates
            // as "over". OpenGL then composites it with (ONE, ONE_MINUS_SRC_ALPHA).
            cba.blendEnable = VK_TRUE;
            cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            cba.colorBlendOp = VK_BLEND_OP_ADD;
            cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            cba.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        std::array<VkDynamicState, 2> dyn{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyi{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyi.dynamicStateCount = static_cast<std::uint32_t>(dyn.size());
        dyi.pDynamicStates = dyn.data();

        VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gp.stageCount = 2;
        gp.pStages = stages.data();
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pDepthStencilState = &ds;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &dyi;
        gp.layout = pipeLayout;
        gp.renderPass = renderPass;
        gp.subpass = 0;
        VkResult r = f.vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gp, nullptr, &out);
        return r == VK_SUCCESS ? true : fail(why, vkText("vkCreateGraphicsPipelines", r));
    }

    // ---- mesh + atlas upload -----------------------------------------------------------------
    bool uploadAssets(CaveMeshCpu const& mesh, Rgba8Image const& image, std::string& why) {
        if (mesh.empty() || !image) return fail(why, "mesh or atlas is empty");
        opaqueIndexCount = mesh.opaqueIndexCount;
        cutoutIndexCount = mesh.cutoutIndexCount;

        std::vector<std::uint16_t> narrow;
        void const* indexData = mesh.indices.data();
        VkDeviceSize ibytes = mesh.indices.size() * sizeof(std::uint32_t);
        indexType = VK_INDEX_TYPE_UINT32;
        if (mesh.vertices.size() <= 65535) {
            narrow.assign(mesh.indices.begin(), mesh.indices.end());
            indexData = narrow.data();
            ibytes = narrow.size() * sizeof(std::uint16_t);
            indexType = VK_INDEX_TYPE_UINT16;
        }
        VkDeviceSize const vbytes = mesh.vertices.size() * sizeof(CaveGpuVertex);
        VkDeviceSize const abytes = image.byteSize();
        auto align16 = [](VkDeviceSize v) { return (v + 15) & ~VkDeviceSize{15}; };
        VkDeviceSize const ioff = align16(vbytes);
        VkDeviceSize const aoff = align16(ioff + ibytes);

        VkBuffer staging = VK_NULL_HANDLE;
        VkDeviceMemory stagingMem = VK_NULL_HANDLE;
        auto cleanup = [&] {
            if (staging) f.vkDestroyBuffer(device, staging, nullptr);
            if (stagingMem) f.vkFreeMemory(device, stagingMem, nullptr);
        };
        if (!makeBuffer(aoff + abytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging, stagingMem, why)) {
            cleanup();
            return false;
        }
        void* mapped = nullptr;
        VkResult r = f.vkMapMemory(device, stagingMem, 0, VK_WHOLE_SIZE, 0, &mapped);
        if (r != VK_SUCCESS) { cleanup(); return fail(why, vkText("vkMapMemory", r)); }
        std::memcpy(mapped, mesh.vertices.data(), vbytes);
        std::memcpy(static_cast<std::uint8_t*>(mapped) + ioff, indexData, ibytes);
        std::memcpy(static_cast<std::uint8_t*>(mapped) + aoff, image.data(), abytes);
        f.vkUnmapMemory(device, stagingMem);

        if (!makeBuffer(vbytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, vbo, vboMem, why)
            || !makeBuffer(ibytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, ibo, iboMem, why)
            || !makeImage(static_cast<std::uint32_t>(image.width), static_cast<std::uint32_t>(image.height), kColorFormat,
                          VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, atlas,
                          atlasMem, atlasView, why)
            || !beginCmd(why)) {
            cleanup();
            return false;
        }

        VkImageMemoryBarrier toDst{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toDst.srcAccessMask = 0;
        toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toDst.srcQueueFamilyIndex = toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.image = atlas;
        toDst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        f.vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                               nullptr, 1, &toDst);

        VkBufferCopy cv{0, 0, vbytes}, ci{ioff, 0, ibytes};
        f.vkCmdCopyBuffer(cmd, staging, vbo, 1, &cv);
        f.vkCmdCopyBuffer(cmd, staging, ibo, 1, &ci);
        VkBufferImageCopy region{};
        region.bufferOffset = aoff;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {static_cast<std::uint32_t>(image.width), static_cast<std::uint32_t>(image.height), 1};
        f.vkCmdCopyBufferToImage(cmd, staging, atlas, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        VkImageMemoryBarrier toRead = toDst;
        toRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkBufferMemoryBarrier bufBarriers[2]{};
        VkBuffer const dst[2] = {vbo, ibo};
        VkAccessFlags const access[2] = {VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, VK_ACCESS_INDEX_READ_BIT};
        for (int i = 0; i < 2; ++i) {
            bufBarriers[i].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
            bufBarriers[i].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            bufBarriers[i].dstAccessMask = access[i];
            bufBarriers[i].srcQueueFamilyIndex = bufBarriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            bufBarriers[i].buffer = dst[i];
            bufBarriers[i].offset = 0;
            bufBarriers[i].size = VK_WHOLE_SIZE;
        }
        f.vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 0, nullptr, 2,
                               bufBarriers, 1, &toRead);
        r = f.vkEndCommandBuffer(cmd);
        if (r != VK_SUCCESS) { cleanup(); return fail(why, vkText("vkEndCommandBuffer", r)); }
        bool const ok = submitAndWait(why);
        cleanup();
        if (!ok) return false;

        VkDescriptorImageInfo di{sampler, atlasView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = descSet;
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &di;
        f.vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
        return true;
    }

    // ---- shared target -----------------------------------------------------------------------
    void destroyTarget() {
        if (!device) return;
        if (framebuffer) f.vkDestroyFramebuffer(device, framebuffer, nullptr);
        if (dView) f.vkDestroyImageView(device, dView, nullptr);
        if (dImage) f.vkDestroyImage(device, dImage, nullptr);
        if (dMem) f.vkFreeMemory(device, dMem, nullptr);
        if (tView) f.vkDestroyImageView(device, tView, nullptr);
        if (tImage) f.vkDestroyImage(device, tImage, nullptr);
        if (tMem) f.vkFreeMemory(device, tMem, nullptr);
        framebuffer = VK_NULL_HANDLE;
        dView = VK_NULL_HANDLE;
        dImage = VK_NULL_HANDLE;
        dMem = VK_NULL_HANDLE;
        tView = VK_NULL_HANDLE;
        tImage = VK_NULL_HANDLE;
        tMem = VK_NULL_HANDLE;
#ifndef AM_VK_HOST_TEST
        if (ahb && ahbRelease) ahbRelease(ahb); // an EGLImage that still references it keeps its own reference
        ahb = nullptr;
#else
        if (readPtr) f.vkUnmapMemory(device, readMem);
        if (readBuf) f.vkDestroyBuffer(device, readBuf, nullptr);
        if (readMem) f.vkFreeMemory(device, readMem, nullptr);
        readPtr = nullptr;
        readBuf = VK_NULL_HANDLE;
        readMem = VK_NULL_HANDLE;
#endif
        tw = th = 0;
    }

    bool createTarget(int w, int h, std::string& why) {
        if (w < 1 || h < 1) return fail(why, "invalid target size");
        auto const uw = static_cast<std::uint32_t>(w), uh = static_cast<std::uint32_t>(h);
        VkResult r;
#ifndef AM_VK_HOST_TEST
        AHardwareBuffer_Desc desc{};
        desc.width = uw;
        desc.height = uh;
        desc.layers = 1;
        desc.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
        desc.usage = AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
        if (ahbAllocate(&desc, &ahb) != 0 || !ahb) {
            ahb = nullptr;
            return fail(why, "AHardwareBuffer_allocate failed for " + std::to_string(w) + "x" + std::to_string(h));
        }
        VkAndroidHardwareBufferFormatPropertiesANDROID fmt{VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_FORMAT_PROPERTIES_ANDROID};
        VkAndroidHardwareBufferPropertiesANDROID props{VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID};
        props.pNext = &fmt;
        r = f.vkGetAndroidHardwareBufferPropertiesANDROID(device, ahb, &props);
        if (r != VK_SUCCESS) return fail(why, vkText("vkGetAndroidHardwareBufferPropertiesANDROID", r));
        if (fmt.format != kColorFormat || !(fmt.formatFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT))
            return fail(why, "driver maps the AHardwareBuffer to a format that cannot be rendered to");

        VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
        ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.pNext = &ext;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = kColorFormat;
        ii.extent = {uw, uh, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        r = f.vkCreateImage(device, &ii, nullptr, &tImage);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateImage(AHardwareBuffer)", r));

        std::uint32_t type = findMemoryType(props.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (type == UINT32_MAX) type = findMemoryType(props.memoryTypeBits, 0);
        if (type == UINT32_MAX) return fail(why, "no memory type accepts the AHardwareBuffer");
        VkImportAndroidHardwareBufferInfoANDROID import{VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID};
        import.buffer = ahb;
        VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
        dedicated.pNext = &import;
        dedicated.image = tImage;
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mai.pNext = &dedicated;
        mai.allocationSize = props.allocationSize;
        mai.memoryTypeIndex = type;
        r = f.vkAllocateMemory(device, &mai, nullptr, &tMem);
        if (r != VK_SUCCESS) return fail(why, vkText("vkAllocateMemory(AHardwareBuffer)", r));
        r = f.vkBindImageMemory(device, tImage, tMem, 0);
        if (r != VK_SUCCESS) return fail(why, vkText("vkBindImageMemory(AHardwareBuffer)", r));
        if (!makeView(tImage, kColorFormat, VK_IMAGE_ASPECT_COLOR_BIT, tView, why)) return false;
#else
        if (!makeImage(uw, uh, kColorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, tImage, tMem, tView, why))
            return false;
        if (!makeBuffer(static_cast<VkDeviceSize>(w) * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, readBuf, readMem, why))
            return false;
        r = f.vkMapMemory(device, readMem, 0, VK_WHOLE_SIZE, 0, &readPtr);
        if (r != VK_SUCCESS) return fail(why, vkText("vkMapMemory(readback)", r));
#endif
        if (!makeImage(uw, uh, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, depthAspect, dImage, dMem, dView, why))
            return false;

        std::array<VkImageView, 2> views{tView, dView};
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = renderPass;
        fi.attachmentCount = 2;
        fi.pAttachments = views.data();
        fi.width = uw;
        fi.height = uh;
        fi.layers = 1;
        r = f.vkCreateFramebuffer(device, &fi, nullptr, &framebuffer);
        if (r != VK_SUCCESS) return fail(why, vkText("vkCreateFramebuffer", r));
        tw = w;
        th = h;
        ++generation;
        return true;
    }

    bool ensureTarget(int w, int h, std::string& why) {
        if (tImage && tw == w && th == h) return true;
        f.vkDeviceWaitIdle(device);
        destroyTarget();
        if (!createTarget(w, h, why)) {
            destroyTarget();
            return false;
        }
        return true;
    }

    // ---- one frame ---------------------------------------------------------------------------
    bool renderFrame(int w, int h, glm::mat4 const& glMvp, float lavaOffsetV, std::span<const CaveGpuVertex> particles,
                     std::string& why) {
        if (!ensureTarget(w, h, why)) return false;
        if (!beginCmd(why)) return false;

        // OpenGL clip space has z in [-1, 1], Vulkan in [0, 1]: z' = 0.5 * z + 0.5 * w. The image is flipped
        // with a negative-height viewport below, so no change to y is needed.
        glm::mat4 clip(1.f);
        clip[2][2] = 0.5f;
        clip[3][2] = 0.5f;
        glm::mat4 const mvp = clip * glMvp;
        float push[17];
        std::memcpy(push, &mvp[0][0], sizeof(float) * 16);
        push[16] = lavaOffsetV;

        std::array<VkClearValue, 2> clear{};
        clear[0].color = {{0.f, 0.f, 0.f, 0.f}};
        clear[1].depthStencil = {1.f, 0};
        VkRenderPassBeginInfo rb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rb.renderPass = renderPass;
        rb.framebuffer = framebuffer;
        rb.renderArea = {{0, 0}, {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)}};
        rb.clearValueCount = 2;
        rb.pClearValues = clear.data();
        f.vkCmdBeginRenderPass(cmd, &rb, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport vp{0.f, static_cast<float>(h), static_cast<float>(w), -static_cast<float>(h), 0.f, 1.f};
        VkRect2D scissor{{0, 0}, {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)}};
        f.vkCmdSetViewport(cmd, 0, 1, &vp);
        f.vkCmdSetScissor(cmd, 0, 1, &scissor);
        f.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeLayout, 0, 1, &descSet, 0, nullptr);
        VkDeviceSize const zero = 0;
        f.vkCmdBindVertexBuffers(cmd, 0, 1, &vbo, &zero);
        f.vkCmdBindIndexBuffer(cmd, ibo, 0, indexType);
        f.vkCmdPushConstants(cmd, pipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), push);
        if (opaqueIndexCount) {
            f.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeOpaque);
            f.vkCmdDrawIndexed(cmd, opaqueIndexCount, 1, 0, 0, 0);
        }
        if (cutoutIndexCount) {
            f.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeCutout);
            f.vkCmdDrawIndexed(cmd, cutoutIndexCount, 1, opaqueIndexCount, 0, 0);
        }
        if (!particles.empty()) {
            const auto count = std::min(particles.size(), kMaxParticleVertices);
            std::memcpy(particlePtr, particles.data(), count * sizeof(CaveGpuVertex)); // host-coherent, mapped for good
            f.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeParticle);
            f.vkCmdBindVertexBuffers(cmd, 0, 1, &particleBuf, &zero);
            f.vkCmdDraw(cmd, static_cast<std::uint32_t>(count), 1, 0, 0);
        }
        f.vkCmdEndRenderPass(cmd);

        VkImageMemoryBarrier handoff{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        handoff.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        handoff.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        handoff.image = tImage;
        handoff.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
#ifndef AM_VK_HOST_TEST
        // Release the image to the OpenGL ES driver (queue family "foreign").
        handoff.dstAccessMask = 0;
        handoff.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        handoff.srcQueueFamilyIndex = family;
        handoff.dstQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT;
        f.vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0,
                               0, nullptr, 0, nullptr, 1, &handoff);
#else
        handoff.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        handoff.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        handoff.srcQueueFamilyIndex = handoff.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        f.vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                               nullptr, 0, nullptr, 1, &handoff);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 1};
        f.vkCmdCopyImageToBuffer(cmd, tImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readBuf, 1, &region);
        VkBufferMemoryBarrier toHost{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        toHost.srcQueueFamilyIndex = toHost.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toHost.buffer = readBuf;
        toHost.size = VK_WHOLE_SIZE;
        f.vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &toHost,
                               0, nullptr);
#endif
        VkResult r = f.vkEndCommandBuffer(cmd);
        if (r != VK_SUCCESS) return fail(why, vkText("vkEndCommandBuffer", r));
        return submitAndWait(why);
    }

    void destroyAll() {
        if (device && !deviceFnsReady) {
            if (f.vkDestroyDevice) f.vkDestroyDevice(device, nullptr); // partially loaded: nothing else was created
            device = VK_NULL_HANDLE;
        }
        if (device) {
            f.vkDeviceWaitIdle(device);
            destroyTarget();
            if (fence) f.vkDestroyFence(device, fence, nullptr);
            if (cmdPool) f.vkDestroyCommandPool(device, cmdPool, nullptr);
            if (pipeOpaque) f.vkDestroyPipeline(device, pipeOpaque, nullptr);
            if (pipeCutout) f.vkDestroyPipeline(device, pipeCutout, nullptr);
            if (pipeParticle) f.vkDestroyPipeline(device, pipeParticle, nullptr);
            if (particlePtr) f.vkUnmapMemory(device, particleMem);
            if (particleBuf) f.vkDestroyBuffer(device, particleBuf, nullptr);
            if (particleMem) f.vkFreeMemory(device, particleMem, nullptr);
            if (pipeLayout) f.vkDestroyPipelineLayout(device, pipeLayout, nullptr);
            if (descPool) f.vkDestroyDescriptorPool(device, descPool, nullptr);
            if (setLayout) f.vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
            if (atlasView) f.vkDestroyImageView(device, atlasView, nullptr);
            if (atlas) f.vkDestroyImage(device, atlas, nullptr);
            if (atlasMem) f.vkFreeMemory(device, atlasMem, nullptr);
            if (vbo) f.vkDestroyBuffer(device, vbo, nullptr);
            if (vboMem) f.vkFreeMemory(device, vboMem, nullptr);
            if (ibo) f.vkDestroyBuffer(device, ibo, nullptr);
            if (iboMem) f.vkFreeMemory(device, iboMem, nullptr);
            if (sampler) f.vkDestroySampler(device, sampler, nullptr);
            if (renderPass) f.vkDestroyRenderPass(device, renderPass, nullptr);
            f.vkDestroyDevice(device, nullptr);
        }
        if (instance && f.vkDestroyInstance) f.vkDestroyInstance(instance, nullptr);
        // libvulkan.so stays loaded on purpose: unloading a driver in a running game is never worth the risk.
        device = VK_NULL_HANDLE;
        instance = VK_NULL_HANDLE;
        deviceFnsReady = false;
        fence = VK_NULL_HANDLE; cmdPool = VK_NULL_HANDLE; pipeOpaque = pipeCutout = pipeParticle = VK_NULL_HANDLE;
        particleBuf = VK_NULL_HANDLE; particleMem = VK_NULL_HANDLE; particlePtr = nullptr;
        pipeLayout = VK_NULL_HANDLE; descPool = VK_NULL_HANDLE; setLayout = VK_NULL_HANDLE;
        atlasView = VK_NULL_HANDLE; atlas = VK_NULL_HANDLE; atlasMem = VK_NULL_HANDLE;
        vbo = ibo = VK_NULL_HANDLE; vboMem = iboMem = VK_NULL_HANDLE;
        sampler = VK_NULL_HANDLE; renderPass = VK_NULL_HANDLE;
    }
};

// ================================================================================================
CaveVulkan::CaveVulkan() = default;
CaveVulkan::~CaveVulkan() = default;

bool CaveVulkan::initialize(CaveMeshCpu const& mesh, Rgba8Image const& atlas, std::string& reason) {
    shutdown();
    mImpl = std::make_unique<Impl>();
    auto& i = *mImpl;
    bool ok = i.loadLoader(reason) && i.createInstance(reason) && i.pickDevice(reason) && i.createDevice(reason)
           && i.createStaticObjects(reason) && i.uploadAssets(mesh, atlas, reason);
    if (!ok) {
        mImpl.reset();
        return false;
    }
    return true;
}

bool CaveVulkan::render(int width, int height, glm::mat4 const& mvp, float lavaOffsetV,
                        std::span<const CaveGpuVertex> particles, std::string& error) {
    if (!mImpl) return fail(error, "Vulkan renderer is not initialized");
    return mImpl->renderFrame(width, height, mvp, lavaOffsetV, particles, error);
}

AHardwareBuffer* CaveVulkan::sharedBuffer() const {
#ifndef AM_VK_HOST_TEST
    return mImpl ? mImpl->ahb : nullptr;
#else
    return nullptr;
#endif
}

std::uint64_t CaveVulkan::targetGeneration() const { return mImpl ? mImpl->generation : 0; }

std::string const& CaveVulkan::deviceName() const {
    static const std::string none;
    return mImpl ? mImpl->deviceName : none;
}

bool CaveVulkan::valid() const { return mImpl && mImpl->device; }

void CaveVulkan::shutdown() { mImpl.reset(); }

#ifdef AM_VK_HOST_TEST
bool CaveVulkan::readLastFrame(std::vector<std::uint8_t>& rgba, int& width, int& height) const {
    if (!mImpl || !mImpl->readPtr) return false;
    width = mImpl->tw;
    height = mImpl->th;
    rgba.assign(static_cast<std::uint8_t*>(mImpl->readPtr),
                static_cast<std::uint8_t*>(mImpl->readPtr) + static_cast<std::size_t>(width) * height * 4);
    return true;
}
#endif

} // namespace animated_mojang::scene
