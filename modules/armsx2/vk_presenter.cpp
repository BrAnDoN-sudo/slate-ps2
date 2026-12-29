#include "vk_presenter.hpp"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

#if defined(__ANDROID__)
    #define VK_USE_PLATFORM_ANDROID_KHR
    #include <android/native_window.h>
    #include <dlfcn.h>
    #include <vulkan/vulkan.h>
    #include <vulkan/vulkan_android.h>
#elif defined(SLATE_LINUX_VULKAN)
    #include <SDL2/SDL.h>
    #include <SDL2/SDL_vulkan.h>
    #include <vulkan/vulkan.h>
#endif

namespace slate::armsx2 {

#if defined(__ANDROID__) || defined(SLATE_LINUX_VULKAN)

namespace {

// Exact ABI match with ARMSX2's 3rdparty/libretro/libretro_vulkan.h (v5 / neg v2).
struct RetroVulkanImage {
    VkImageView image_view;
    VkImageLayout image_layout;
    VkImageViewCreateInfo create_info;
};

struct RetroVulkanContext {
    VkPhysicalDevice gpu;
    VkDevice device;
    VkQueue queue;
    uint32_t queue_family_index;
    VkQueue presentation_queue;
    uint32_t presentation_queue_family_index;
};

using FnGetAppInfo = const VkApplicationInfo* (*)(void);
using FnCreateDevice = bool (*)(
    RetroVulkanContext* context,
    VkInstance instance,
    VkPhysicalDevice gpu,
    VkSurfaceKHR surface,
    PFN_vkGetInstanceProcAddr get_instance_proc_addr,
    const char** required_device_extensions,
    unsigned num_required_device_extensions,
    const char** required_device_layers,
    unsigned num_required_device_layers,
    const VkPhysicalDeviceFeatures* required_features
);
using FnDestroyDevice = void (*)(void);

struct RetroNegIfaceVulkan {
    unsigned interface_type;
    unsigned interface_version;
    FnGetAppInfo get_application_info;
    FnCreateDevice create_device;
    FnDestroyDevice destroy_device;
};

using FnSetImage = void (*)(void*, const RetroVulkanImage*, uint32_t, const VkSemaphore*, uint32_t);
using FnGetSyncIndex = uint32_t (*)(void*);
using FnGetSyncIndexMask = uint32_t (*)(void*);
using FnSetCommandBuffers = void (*)(void*, uint32_t, const VkCommandBuffer*);
using FnWaitSyncIndex = void (*)(void*);
using FnLockQueue = void (*)(void*);
using FnUnlockQueue = void (*)(void*);
using FnSetSignalSemaphore = void (*)(void*, VkSemaphore);

struct RetroHwRenderInterfaceVulkan {
    unsigned interface_type;
    unsigned interface_version;
    void* handle;
    VkInstance instance;
    VkPhysicalDevice gpu;
    VkDevice device;
    PFN_vkGetDeviceProcAddr get_device_proc_addr;
    PFN_vkGetInstanceProcAddr get_instance_proc_addr;
    VkQueue queue;
    unsigned queue_index;
    FnSetImage set_image;
    FnGetSyncIndex get_sync_index;
    FnGetSyncIndexMask get_sync_index_mask;
    FnSetCommandBuffers set_command_buffers;
    FnWaitSyncIndex wait_sync_index;
    FnLockQueue lock_queue;
    FnUnlockQueue unlock_queue;
    FnSetSignalSemaphore set_signal_semaphore;
};

constexpr uint32_t kMaxFrames = 4;

struct FrameSync {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkSemaphore acquire_sem = VK_NULL_HANDLE;
    VkSemaphore render_done_sem = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
};

} // namespace

struct VulkanPresenter::Impl {
    void* vk_lib = nullptr;
    PFN_vkGetInstanceProcAddr get_instance_proc_addr = nullptr;
    PFN_vkGetDeviceProcAddr get_device_proc_addr = nullptr;

    PFN_vkCreateInstance vkCreateInstance = nullptr;
    PFN_vkDestroyInstance vkDestroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties = nullptr;
    PFN_vkCreateDevice vkCreateDevice = nullptr;
    PFN_vkDestroyDevice vkDestroyDevice = nullptr;
    PFN_vkGetDeviceQueue vkGetDeviceQueue = nullptr;
    PFN_vkDeviceWaitIdle vkDeviceWaitIdle = nullptr;
#if defined(__ANDROID__)
    PFN_vkCreateAndroidSurfaceKHR vkCreateAndroidSurfaceKHR = nullptr;
#endif
    PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR = nullptr;
    PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR = nullptr;
    PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR = nullptr;
    PFN_vkQueuePresentKHR vkQueuePresentKHR = nullptr;
    PFN_vkCreateCommandPool vkCreateCommandPool = nullptr;
    PFN_vkDestroyCommandPool vkDestroyCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers = nullptr;
    PFN_vkResetCommandBuffer vkResetCommandBuffer = nullptr;
    PFN_vkBeginCommandBuffer vkBeginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer vkEndCommandBuffer = nullptr;
    PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier = nullptr;
    PFN_vkCmdBlitImage vkCmdBlitImage = nullptr;
    PFN_vkCmdClearColorImage vkCmdClearColorImage = nullptr;
    PFN_vkCreateSemaphore vkCreateSemaphore = nullptr;
    PFN_vkDestroySemaphore vkDestroySemaphore = nullptr;
    PFN_vkCreateFence vkCreateFence = nullptr;
    PFN_vkDestroyFence vkDestroyFence = nullptr;
    PFN_vkWaitForFences vkWaitForFences = nullptr;
    PFN_vkResetFences vkResetFences = nullptr;
    PFN_vkQueueSubmit vkQueueSubmit = nullptr;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queue_family = 0;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkExtent2D extent{};
    VkFormat swap_format = VK_FORMAT_R8G8B8A8_UNORM;
    std::vector<VkImage> swap_images;
    VkCommandPool cmd_pool = VK_NULL_HANDLE;
    FrameSync frames[kMaxFrames]{};
    uint32_t sync_index = 0;

    std::mutex queue_mutex;
    std::mutex present_mutex;
    RetroHwRenderInterfaceVulkan iface{};
    const RetroNegIfaceVulkan* neg_iface = nullptr;
    bool core_created_device = false;
    bool active = false;
    std::string driver_name = "system";

    // Logical SurfaceView dimensions (used to prevent portrait currentExtent squish)
    uint32_t view_width = 0;
    uint32_t view_height = 0;
    float target_aspect = 4.0f / 3.0f;

    // Per-frame state supplied by ARMSX2 before retro_video_refresh_t
    VkImage pending_image = VK_NULL_HANDLE;
    VkImageLayout pending_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkExtent2D pending_extent{};
    uint32_t last_src_width = 0;
    uint32_t last_src_height = 0;
    uint32_t frame_ring_count = 0;
    bool logged_geometry = false;
    std::vector<VkSemaphore> pending_wait_sems;
    std::vector<VkCommandBuffer> pending_cmds;
    VkSemaphore pending_signal_sem = VK_NULL_HANDLE;

    Ps2CoreLogFn log_fn = nullptr;
    void* log_ud = nullptr;

    void log(Ps2CoreLogLevel lvl, const std::string& msg) const {
        if (log_fn) log_fn(lvl, msg.c_str(), log_ud);
    }

    template <typename T>
    void load_inst(T& fn, const char* name) {
        fn = reinterpret_cast<T>(get_instance_proc_addr(instance, name));
    }

    template <typename T>
    void load_dev(T& fn, const char* name) {
        fn = reinterpret_cast<T>(get_device_proc_addr(device, name));
    }

    void destroy_swapchain() {
        if (device && vkDeviceWaitIdle) vkDeviceWaitIdle(device);
        for (uint32_t i = 0; i < kMaxFrames; ++i) {
            if (frames[i].fence && vkDestroyFence) vkDestroyFence(device, frames[i].fence, nullptr);
            if (frames[i].acquire_sem && vkDestroySemaphore) vkDestroySemaphore(device, frames[i].acquire_sem, nullptr);
            if (frames[i].render_done_sem && vkDestroySemaphore) vkDestroySemaphore(device, frames[i].render_done_sem, nullptr);
            frames[i] = {};
        }
        if (cmd_pool && vkDestroyCommandPool) {
            vkDestroyCommandPool(device, cmd_pool, nullptr);
            cmd_pool = VK_NULL_HANDLE;
        }
        if (swapchain && vkDestroySwapchainKHR) {
            vkDestroySwapchainKHR(device, swapchain, nullptr);
            swapchain = VK_NULL_HANDLE;
        }
        swap_images.clear();
    }

    bool create_swapchain(uint32_t width, uint32_t height) {
        VkSurfaceCapabilitiesKHR caps{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps) != VK_SUCCESS) {
            log(PS2CORE_LOG_ERROR, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed.");
            return false;
        }

        uint32_t fmt_count = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &fmt_count, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(fmt_count);
        if (fmt_count > 0) {
            vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &fmt_count, formats.data());
        }
        VkSurfaceFormatKHR chosen{VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
        for (const auto& f : formats) {
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) {
                chosen = f;
                break;
            }
        }
        swap_format = chosen.format;

        view_width = width > 0 ? width : view_width;
        view_height = height > 0 ? height : view_height;

        const VkSurfaceTransformFlagBitsKHR pre_transform =
            (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                : caps.currentTransform;

        // On Android, caps.currentExtent can report the panel's portrait size even
        // when the SurfaceView is landscape. Prefer actual view dimensions when using
        // IDENTITY preTransform.
        uint32_t req_w = (caps.currentExtent.width != UINT32_MAX) ? caps.currentExtent.width : std::max(1u, view_width);
        uint32_t req_h = (caps.currentExtent.height != UINT32_MAX) ? caps.currentExtent.height : std::max(1u, view_height);
        if (view_width > 0 && view_height > 0 && pre_transform == VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) {
            req_w = view_width;
            req_h = view_height;
        }
        extent.width = std::clamp(req_w, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = std::clamp(req_h, caps.minImageExtent.height, caps.maxImageExtent.height);

        uint32_t img_count = std::max(2u, std::min(3u, caps.minImageCount + 1));
        if (caps.maxImageCount > 0 && img_count > caps.maxImageCount) {
            img_count = caps.maxImageCount;
        }
        img_count = std::min(img_count, kMaxFrames);

        VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        sci.surface = surface;
        sci.minImageCount = img_count;
        sci.imageFormat = chosen.format;
        sci.imageColorSpace = chosen.colorSpace;
        sci.imageExtent = extent;
        sci.imageArrayLayers = 1;
        sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        sci.preTransform = pre_transform;
        sci.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
            ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
            : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        sci.clipped = VK_TRUE;

        log(PS2CORE_LOG_INFO,
            "Swapchain view=" + std::to_string(view_width) + "x" + std::to_string(view_height) +
            " cap=" + std::to_string(caps.currentExtent.width) + "x" + std::to_string(caps.currentExtent.height) +
            " ext=" + std::to_string(extent.width) + "x" + std::to_string(extent.height) +
            " xf=" + std::to_string(static_cast<unsigned>(pre_transform)));

        if (vkCreateSwapchainKHR(device, &sci, nullptr, &swapchain) != VK_SUCCESS) {
            log(PS2CORE_LOG_ERROR, "vkCreateSwapchainKHR failed.");
            return false;
        }

        uint32_t actual = 0;
        vkGetSwapchainImagesKHR(device, swapchain, &actual, nullptr);
        swap_images.resize(actual);
        vkGetSwapchainImagesKHR(device, swapchain, &actual, swap_images.data());
        frame_ring_count = std::min<uint32_t>(actual, kMaxFrames);

        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = queue_family;
        if (vkCreateCommandPool(device, &pci, nullptr, &cmd_pool) != VK_SUCCESS) {
            log(PS2CORE_LOG_ERROR, "vkCreateCommandPool failed.");
            return false;
        }

        for (uint32_t i = 0; i < frame_ring_count; ++i) {
            VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ai.commandPool = cmd_pool;
            ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ai.commandBufferCount = 1;
            vkAllocateCommandBuffers(device, &ai, &frames[i].cmd);

            VkSemaphoreCreateInfo smci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            vkCreateSemaphore(device, &smci, nullptr, &frames[i].acquire_sem);
            vkCreateSemaphore(device, &smci, nullptr, &frames[i].render_done_sem);

            VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            vkCreateFence(device, &fci, nullptr, &frames[i].fence);
        }
        sync_index = 0;
        return frame_ring_count > 0;
    }

    static void cb_set_image(void* h, const RetroVulkanImage* img, uint32_t num_sem, const VkSemaphore* sems, uint32_t) {
        auto* self = static_cast<Impl*>(h);
        if (!self) return;
        if (!img) {
            self->pending_image = VK_NULL_HANDLE;
            self->pending_wait_sems.clear();
            return;
        }
        self->pending_image = img->create_info.image;
        self->pending_layout = img->image_layout;
        self->pending_extent = self->extent;
        self->pending_wait_sems.clear();
        for (uint32_t i = 0; i < num_sem && sems; ++i) {
            self->pending_wait_sems.push_back(sems[i]);
        }
    }

    static uint32_t cb_get_sync_index(void* h) {
        auto* self = static_cast<Impl*>(h);
        return self ? self->sync_index : 0u;
    }

    static uint32_t cb_get_sync_index_mask(void* h) {
        auto* self = static_cast<Impl*>(h);
        if (!self || self->frame_ring_count == 0) return 1u;
        return (1u << self->frame_ring_count) - 1u;
    }

    static void cb_set_cmd_buffers(void* h, uint32_t num_cmd, const VkCommandBuffer* cmds) {
        auto* self = static_cast<Impl*>(h);
        if (!self) return;
        self->pending_cmds.clear();
        for (uint32_t i = 0; i < num_cmd && cmds; ++i) {
            self->pending_cmds.push_back(cmds[i]);
        }
    }

    static void cb_wait_sync_index(void* h) {
        auto* self = static_cast<Impl*>(h);
        if (!self || !self->device) return;
        FrameSync& fs = self->frames[self->sync_index % kMaxFrames];
        if (fs.fence) {
            self->vkWaitForFences(self->device, 1, &fs.fence, VK_TRUE, UINT64_MAX);
        }
    }

    static void cb_lock_queue(void* h) {
        auto* self = static_cast<Impl*>(h);
        if (self) self->queue_mutex.lock();
    }

    static void cb_unlock_queue(void* h) {
        auto* self = static_cast<Impl*>(h);
        if (self) self->queue_mutex.unlock();
    }

    static void cb_set_signal_semaphore(void* h, VkSemaphore sem) {
        auto* self = static_cast<Impl*>(h);
        if (self) self->pending_signal_sem = sem;
    }
};

VulkanPresenter::VulkanPresenter() : impl_(new Impl()) {}
VulkanPresenter::~VulkanPresenter() {
    shutdown();
    delete impl_;
}

bool VulkanPresenter::is_supported() const { return true; }
bool VulkanPresenter::is_active() const { return impl_->active; }
bool VulkanPresenter::has_image() const { return impl_->pending_image != VK_NULL_HANDLE; }
std::string VulkanPresenter::active_driver_name() const { return impl_->driver_name; }

bool VulkanPresenter::initialize(
    void* native_window,
    uint32_t width,
    uint32_t height,
    const std::string& custom_driver_path,
    const retro_hw_render_context_negotiation_interface* neg_iface_base,
    Ps2CoreLogFn log_fn,
    void* log_ud
) {
    shutdown();
    impl_->log_fn = log_fn;
    impl_->log_ud = log_ud;
    if (!native_window) {
        impl_->log(PS2CORE_LOG_WARN, "No native window attached yet; Vulkan presenter waiting for surface.");
        return false;
    }

    impl_->driver_name = custom_driver_path.empty() ? "system" : custom_driver_path;
#if defined(__ANDROID__)
    const char* lib_path = "libvulkan.so";
    impl_->vk_lib = dlopen(lib_path, RTLD_NOW | RTLD_LOCAL);
    if (!impl_->vk_lib) {
        impl_->log(PS2CORE_LOG_ERROR, "Failed to load libvulkan.so.");
        return false;
    }
    impl_->get_instance_proc_addr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(impl_->vk_lib, "vkGetInstanceProcAddr")
    );
    if (!impl_->get_instance_proc_addr) {
        impl_->log(PS2CORE_LOG_ERROR, "libvulkan.so missing vkGetInstanceProcAddr.");
        return false;
    }
#elif defined(SLATE_LINUX_VULKAN)
    SDL_Window* sdl_win = static_cast<SDL_Window*>(native_window);
    impl_->get_instance_proc_addr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        SDL_Vulkan_GetVkGetInstanceProcAddr()
    );
    if (!impl_->get_instance_proc_addr) {
        impl_->log(PS2CORE_LOG_ERROR, "SDL_Vulkan_GetVkGetInstanceProcAddr returned null.");
        return false;
    }
#endif

    impl_->vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(
        impl_->get_instance_proc_addr(VK_NULL_HANDLE, "vkCreateInstance")
    );
    if (!impl_->vkCreateInstance) return false;

    const auto* neg = reinterpret_cast<const RetroNegIfaceVulkan*>(neg_iface_base);
    impl_->neg_iface = neg;

    VkApplicationInfo default_app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    default_app.pApplicationName = "SlatePS2";
    default_app.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    default_app.pEngineName = "SlatePS2";
    default_app.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    default_app.apiVersion = VK_API_VERSION_1_1;

    const VkApplicationInfo* app_info = (neg && neg->get_application_info) ? neg->get_application_info() : nullptr;
    if (!app_info) app_info = &default_app;

    std::vector<const char*> inst_exts;
#if defined(__ANDROID__)
    inst_exts.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    inst_exts.push_back(VK_KHR_ANDROID_SURFACE_EXTENSION_NAME);
#elif defined(SLATE_LINUX_VULKAN)
    unsigned ext_count = 0;
    if (!SDL_Vulkan_GetInstanceExtensions(sdl_win, &ext_count, nullptr) || ext_count == 0) {
        impl_->log(PS2CORE_LOG_ERROR, "SDL_Vulkan_GetInstanceExtensions failed.");
        return false;
    }
    inst_exts.resize(ext_count);
    if (!SDL_Vulkan_GetInstanceExtensions(sdl_win, &ext_count, inst_exts.data())) {
        impl_->log(PS2CORE_LOG_ERROR, "SDL_Vulkan_GetInstanceExtensions failed to enumerate names.");
        return false;
    }
#endif

    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = app_info;
    ici.enabledExtensionCount = static_cast<uint32_t>(inst_exts.size());
    ici.ppEnabledExtensionNames = inst_exts.data();

    if (impl_->vkCreateInstance(&ici, nullptr, &impl_->instance) != VK_SUCCESS) {
        impl_->log(PS2CORE_LOG_ERROR, "vkCreateInstance failed.");
        return false;
    }

    impl_->load_inst(impl_->vkDestroyInstance, "vkDestroyInstance");
    impl_->load_inst(impl_->vkEnumeratePhysicalDevices, "vkEnumeratePhysicalDevices");
    impl_->load_inst(impl_->vkGetPhysicalDeviceProperties, "vkGetPhysicalDeviceProperties");
    impl_->load_inst(impl_->vkGetPhysicalDeviceQueueFamilyProperties, "vkGetPhysicalDeviceQueueFamilyProperties");
    impl_->load_inst(impl_->vkCreateDevice, "vkCreateDevice");
#if defined(__ANDROID__)
    impl_->load_inst(impl_->vkCreateAndroidSurfaceKHR, "vkCreateAndroidSurfaceKHR");
#endif
    impl_->load_inst(impl_->vkDestroySurfaceKHR, "vkDestroySurfaceKHR");
    impl_->load_inst(impl_->vkGetPhysicalDeviceSurfaceSupportKHR, "vkGetPhysicalDeviceSurfaceSupportKHR");
    impl_->load_inst(impl_->vkGetPhysicalDeviceSurfaceCapabilitiesKHR, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    impl_->load_inst(impl_->vkGetPhysicalDeviceSurfaceFormatsKHR, "vkGetPhysicalDeviceSurfaceFormatsKHR");
    impl_->load_inst(impl_->get_device_proc_addr, "vkGetDeviceProcAddr");

#if defined(__ANDROID__)
    VkAndroidSurfaceCreateInfoKHR asci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    asci.window = static_cast<ANativeWindow*>(native_window);
    if (impl_->vkCreateAndroidSurfaceKHR(impl_->instance, &asci, nullptr, &impl_->surface) != VK_SUCCESS) {
        impl_->log(PS2CORE_LOG_ERROR, "vkCreateAndroidSurfaceKHR failed.");
        return false;
    }
#elif defined(SLATE_LINUX_VULKAN)
    if (!SDL_Vulkan_CreateSurface(sdl_win, impl_->instance, &impl_->surface)) {
        impl_->log(PS2CORE_LOG_ERROR, std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError());
        return false;
    }
#endif

    uint32_t gpu_count = 0;
    impl_->vkEnumeratePhysicalDevices(impl_->instance, &gpu_count, nullptr);
    if (gpu_count == 0) {
        impl_->log(PS2CORE_LOG_ERROR, "No Vulkan physical devices available.");
        return false;
    }
    std::vector<VkPhysicalDevice> gpus(gpu_count);
    impl_->vkEnumeratePhysicalDevices(impl_->instance, &gpu_count, gpus.data());
    impl_->gpu = gpus[0];

    VkPhysicalDeviceProperties props{};
    impl_->vkGetPhysicalDeviceProperties(impl_->gpu, &props);
    impl_->log(PS2CORE_LOG_INFO, std::string("Vulkan GPU: ") + props.deviceName);

    const char* dev_exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    bool device_ready = false;
    if (neg && neg->create_device) {
        RetroVulkanContext rctx{};
        if (neg->create_device(
                &rctx,
                impl_->instance,
                impl_->gpu,
                impl_->surface,
                impl_->get_instance_proc_addr,
                dev_exts,
                1,
                nullptr,
                0,
                nullptr
            )) {
            impl_->gpu = rctx.gpu;
            impl_->device = rctx.device;
            impl_->queue = rctx.queue;
            impl_->queue_family = rctx.queue_family_index;
            impl_->core_created_device = true;
            device_ready = true;
            impl_->log(PS2CORE_LOG_INFO, "Negotiated shared VkDevice with ARMSX2 GSDeviceVK.");
        } else {
            impl_->log(PS2CORE_LOG_ERROR, "ARMSX2 create_device returned false; cannot share VkDevice.");
            return false;
        }
    }

    if (!device_ready) {
        uint32_t qf_count = 0;
        impl_->vkGetPhysicalDeviceQueueFamilyProperties(impl_->gpu, &qf_count, nullptr);
        std::vector<VkQueueFamilyProperties> qfs(qf_count);
        impl_->vkGetPhysicalDeviceQueueFamilyProperties(impl_->gpu, &qf_count, qfs.data());
        for (uint32_t i = 0; i < qf_count; ++i) {
            VkBool32 present_ok = VK_FALSE;
            impl_->vkGetPhysicalDeviceSurfaceSupportKHR(impl_->gpu, i, impl_->surface, &present_ok);
            if ((qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present_ok) {
                impl_->queue_family = i;
                break;
            }
        }
        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qci.queueFamilyIndex = impl_->queue_family;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;

        VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        dci.enabledExtensionCount = 1;
        dci.ppEnabledExtensionNames = dev_exts;
        if (impl_->vkCreateDevice(impl_->gpu, &dci, nullptr, &impl_->device) != VK_SUCCESS) {
            impl_->log(PS2CORE_LOG_ERROR, "vkCreateDevice failed.");
            return false;
        }
    }

    impl_->load_dev(impl_->vkDestroyDevice, "vkDestroyDevice");
    impl_->load_dev(impl_->vkGetDeviceQueue, "vkGetDeviceQueue");
    impl_->load_dev(impl_->vkDeviceWaitIdle, "vkDeviceWaitIdle");
    impl_->load_dev(impl_->vkCreateSwapchainKHR, "vkCreateSwapchainKHR");
    impl_->load_dev(impl_->vkDestroySwapchainKHR, "vkDestroySwapchainKHR");
    impl_->load_dev(impl_->vkGetSwapchainImagesKHR, "vkGetSwapchainImagesKHR");
    impl_->load_dev(impl_->vkAcquireNextImageKHR, "vkAcquireNextImageKHR");
    impl_->load_dev(impl_->vkQueuePresentKHR, "vkQueuePresentKHR");
    impl_->load_dev(impl_->vkCreateCommandPool, "vkCreateCommandPool");
    impl_->load_dev(impl_->vkDestroyCommandPool, "vkDestroyCommandPool");
    impl_->load_dev(impl_->vkAllocateCommandBuffers, "vkAllocateCommandBuffers");
    impl_->load_dev(impl_->vkResetCommandBuffer, "vkResetCommandBuffer");
    impl_->load_dev(impl_->vkBeginCommandBuffer, "vkBeginCommandBuffer");
    impl_->load_dev(impl_->vkEndCommandBuffer, "vkEndCommandBuffer");
    impl_->load_dev(impl_->vkCmdPipelineBarrier, "vkCmdPipelineBarrier");
    impl_->load_dev(impl_->vkCmdBlitImage, "vkCmdBlitImage");
    impl_->load_dev(impl_->vkCmdClearColorImage, "vkCmdClearColorImage");
    impl_->load_dev(impl_->vkCreateSemaphore, "vkCreateSemaphore");
    impl_->load_dev(impl_->vkDestroySemaphore, "vkDestroySemaphore");
    impl_->load_dev(impl_->vkCreateFence, "vkCreateFence");
    impl_->load_dev(impl_->vkDestroyFence, "vkDestroyFence");
    impl_->load_dev(impl_->vkWaitForFences, "vkWaitForFences");
    impl_->load_dev(impl_->vkResetFences, "vkResetFences");
    impl_->load_dev(impl_->vkQueueSubmit, "vkQueueSubmit");

    if (!impl_->queue) {
        impl_->vkGetDeviceQueue(impl_->device, impl_->queue_family, 0, &impl_->queue);
    }

    if (!impl_->create_swapchain(width, height)) {
        return false;
    }

    impl_->iface = {};
    impl_->iface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
    impl_->iface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
    impl_->iface.handle = impl_;
    impl_->iface.instance = impl_->instance;
    impl_->iface.gpu = impl_->gpu;
    impl_->iface.device = impl_->device;
    impl_->iface.get_device_proc_addr = impl_->get_device_proc_addr;
    impl_->iface.get_instance_proc_addr = impl_->get_instance_proc_addr;
    impl_->iface.queue = impl_->queue;
    impl_->iface.queue_index = impl_->queue_family;
    impl_->iface.set_image = Impl::cb_set_image;
    impl_->iface.get_sync_index = Impl::cb_get_sync_index;
    impl_->iface.get_sync_index_mask = Impl::cb_get_sync_index_mask;
    impl_->iface.set_command_buffers = Impl::cb_set_cmd_buffers;
    impl_->iface.wait_sync_index = Impl::cb_wait_sync_index;
    impl_->iface.lock_queue = Impl::cb_lock_queue;
    impl_->iface.unlock_queue = Impl::cb_unlock_queue;
    impl_->iface.set_signal_semaphore = Impl::cb_set_signal_semaphore;

    impl_->active = true;
    return true;
}

bool VulkanPresenter::resize_surface(void*, uint32_t width, uint32_t height) {
    std::lock_guard<std::mutex> lock(impl_->present_mutex);
    if (!impl_->active || !impl_->device || !impl_->surface) return false;
    impl_->destroy_swapchain();
    return impl_->create_swapchain(width, height);
}

void VulkanPresenter::set_target_aspect(float aspect) {
    if (aspect > 0.5f && aspect < 3.0f) {
        impl_->target_aspect = aspect;
    }
}

void* VulkanPresenter::get_hw_render_interface() {
    return impl_->active ? &impl_->iface : nullptr;
}

bool VulkanPresenter::present_frame(uint32_t src_width, uint32_t src_height) {
    std::lock_guard<std::mutex> present_lock(impl_->present_mutex);
    if (!impl_->active || impl_->frame_ring_count == 0 || impl_->swap_images.empty()) return false;

    FrameSync& fs = impl_->frames[impl_->sync_index % impl_->frame_ring_count];
    impl_->vkWaitForFences(impl_->device, 1, &fs.fence, VK_TRUE, UINT64_MAX);
    impl_->vkResetFences(impl_->device, 1, &fs.fence);

    uint32_t image_index = 0;
    const VkResult acq = impl_->vkAcquireNextImageKHR(
        impl_->device, impl_->swapchain, UINT64_MAX, fs.acquire_sem, VK_NULL_HANDLE, &image_index
    );
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
        impl_->destroy_swapchain();
        return impl_->create_swapchain(impl_->view_width, impl_->view_height);
    }
    if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
        impl_->log(PS2CORE_LOG_ERROR, "vkAcquireNextImageKHR failed: " + std::to_string(static_cast<int>(acq)));
        return false;
    }

    if (src_width > 0 && src_height > 0) {
        impl_->last_src_width = src_width;
        impl_->last_src_height = src_height;
    }

    VkImage dst = impl_->swap_images[image_index];
    impl_->vkResetCommandBuffer(fs.cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    impl_->vkBeginCommandBuffer(fs.cmd, &bi);

    // Transition swapchain image UNDEFINED -> TRANSFER_DST_OPTIMAL
    VkImageMemoryBarrier to_dst{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    to_dst.srcAccessMask = 0;
    to_dst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    to_dst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    to_dst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    to_dst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_dst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_dst.image = dst;
    to_dst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    impl_->vkCmdPipelineBarrier(
        fs.cmd,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &to_dst
    );

    // Clear swapchain image to dark slate so pillarbox/letterbox bars stay clean.
    VkClearColorValue clear{{0.043f, 0.051f, 0.063f, 1.0f}};
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    impl_->vkCmdClearColorImage(fs.cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);

    if (impl_->pending_image != VK_NULL_HANDLE) {
        const uint32_t bw = std::max(1u, impl_->last_src_width > 0 ? impl_->last_src_width : impl_->pending_extent.width);
        const uint32_t bh = std::max(1u, impl_->last_src_height > 0 ? impl_->last_src_height : impl_->pending_extent.height);
        const VkImageLayout src_layout = impl_->pending_layout;
        const bool need_transition =
            src_layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
            src_layout != VK_IMAGE_LAYOUT_GENERAL;

        // Vulkan spec requires TRANSFER_SRC_OPTIMAL or GENERAL for vkCmdBlitImage.
        if (need_transition) {
            VkImageMemoryBarrier src_to_transfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            src_to_transfer.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
            src_to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            src_to_transfer.oldLayout = src_layout;
            src_to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            src_to_transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            src_to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            src_to_transfer.image = impl_->pending_image;
            src_to_transfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            impl_->vkCmdPipelineBarrier(
                fs.cmd,
                VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                0, 0, nullptr, 0, nullptr, 1, &src_to_transfer
            );
        }

        // Compute target 4:3 (or 16:9 widescreen) rect in logical SurfaceView coordinates,
        // then map into the physical swapchain extent so portrait-locked WSI buffers never squish.
        const float logical_w = static_cast<float>(std::max(1u, impl_->view_width > 0 ? impl_->view_width : impl_->extent.width));
        const float logical_h = static_cast<float>(std::max(1u, impl_->view_height > 0 ? impl_->view_height : impl_->extent.height));
        const float ext_w = static_cast<float>(std::max(1u, impl_->extent.width));
        const float ext_h = static_cast<float>(std::max(1u, impl_->extent.height));
        const float display_aspect = impl_->target_aspect > 0.5f ? impl_->target_aspect : (4.0f / 3.0f);
        const float logical_aspect = logical_w / logical_h;

        float lx = 0.0f, ly = 0.0f, lw = logical_w, lh = logical_h;
        if (display_aspect > logical_aspect) {
            lh = logical_w / display_aspect;
            ly = (logical_h - lh) * 0.5f;
        } else {
            lw = logical_h * display_aspect;
            lx = (logical_w - lw) * 0.5f;
        }

        const float sx = ext_w / logical_w;
        const float sy = ext_h / logical_h;
        const int32_t out_x0 = std::clamp(static_cast<int32_t>(lx * sx + 0.5f), 0, static_cast<int32_t>(impl_->extent.width) - 1);
        const int32_t out_y0 = std::clamp(static_cast<int32_t>(ly * sy + 0.5f), 0, static_cast<int32_t>(impl_->extent.height) - 1);
        const int32_t out_x1 = std::clamp(static_cast<int32_t>((lx + lw) * sx + 0.5f), out_x0 + 1, static_cast<int32_t>(impl_->extent.width));
        const int32_t out_y1 = std::clamp(static_cast<int32_t>((ly + lh) * sy + 0.5f), out_y0 + 1, static_cast<int32_t>(impl_->extent.height));

        if (!impl_->logged_geometry) {
            impl_->logged_geometry = true;
            impl_->log(PS2CORE_LOG_INFO,
                "Blit src=" + std::to_string(bw) + "x" + std::to_string(bh) +
                " dst=(" + std::to_string(out_x0) + "," + std::to_string(out_y0) + ")-(" +
                std::to_string(out_x1) + "," + std::to_string(out_y1) + ")");
        }

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {static_cast<int32_t>(bw), static_cast<int32_t>(bh), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {out_x0, out_y0, 0};
        blit.dstOffsets[1] = {out_x1, out_y1, 1};
        impl_->vkCmdBlitImage(
            fs.cmd,
            impl_->pending_image,
            need_transition ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : src_layout,
            dst,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1, &blit, VK_FILTER_LINEAR
        );

        // Restore ARMSX2's expected layout so cached-frame replays stay spec-compliant.
        if (need_transition) {
            VkImageMemoryBarrier src_restore{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            src_restore.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            src_restore.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            src_restore.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            src_restore.newLayout = src_layout;
            src_restore.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            src_restore.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            src_restore.image = impl_->pending_image;
            src_restore.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            impl_->vkCmdPipelineBarrier(
                fs.cmd,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                0, 0, nullptr, 0, nullptr, 1, &src_restore
            );
        }
    }

    // Transition swapchain image TRANSFER_DST_OPTIMAL -> PRESENT_SRC_KHR
    VkImageMemoryBarrier to_present{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    to_present.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    to_present.dstAccessMask = 0;
    to_present.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    to_present.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    to_present.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_present.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_present.image = dst;
    to_present.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    impl_->vkCmdPipelineBarrier(
        fs.cmd,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
        0, 0, nullptr, 0, nullptr, 1, &to_present
    );

    impl_->vkEndCommandBuffer(fs.cmd);

    std::vector<VkSemaphore> wait_sems;
    std::vector<VkPipelineStageFlags> wait_stages;
    wait_sems.push_back(fs.acquire_sem);
    wait_stages.push_back(VK_PIPELINE_STAGE_TRANSFER_BIT);
    for (VkSemaphore s : impl_->pending_wait_sems) {
        wait_sems.push_back(s);
        wait_stages.push_back(VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    }
    impl_->pending_wait_sems.clear();

    std::vector<VkSemaphore> sig_sems;
    sig_sems.push_back(fs.render_done_sem);
    if (impl_->pending_signal_sem != VK_NULL_HANDLE) {
        sig_sems.push_back(impl_->pending_signal_sem);
        impl_->pending_signal_sem = VK_NULL_HANDLE;
    }

    std::vector<VkCommandBuffer> submit_cmds = impl_->pending_cmds;
    impl_->pending_cmds.clear();
    submit_cmds.push_back(fs.cmd);

    std::lock_guard<std::mutex> lock(impl_->queue_mutex);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = static_cast<uint32_t>(wait_sems.size());
    si.pWaitSemaphores = wait_sems.data();
    si.pWaitDstStageMask = wait_stages.data();
    si.commandBufferCount = static_cast<uint32_t>(submit_cmds.size());
    si.pCommandBuffers = submit_cmds.data();
    si.signalSemaphoreCount = static_cast<uint32_t>(sig_sems.size());
    si.pSignalSemaphores = sig_sems.data();

    const VkResult sub = impl_->vkQueueSubmit(impl_->queue, 1, &si, fs.fence);
    if (sub != VK_SUCCESS) {
        impl_->log(PS2CORE_LOG_ERROR, "vkQueueSubmit failed: " + std::to_string(static_cast<int>(sub)));
        return false;
    }

    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &fs.render_done_sem;
    pi.swapchainCount = 1;
    pi.pSwapchains = &impl_->swapchain;
    pi.pImageIndices = &image_index;
    const VkResult pres = impl_->vkQueuePresentKHR(impl_->queue, &pi);
    if (pres == VK_ERROR_OUT_OF_DATE_KHR) {
        impl_->destroy_swapchain();
        impl_->create_swapchain(impl_->view_width, impl_->view_height);
    } else if (pres != VK_SUCCESS && pres != VK_SUBOPTIMAL_KHR) {
        impl_->log(PS2CORE_LOG_ERROR, "vkQueuePresentKHR failed: " + std::to_string(static_cast<int>(pres)));
        return false;
    }

    if (impl_->frame_ring_count > 0) {
        impl_->sync_index = (impl_->sync_index + 1) % impl_->frame_ring_count;
    }
    return true;
}

void VulkanPresenter::shutdown() {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->present_mutex);
    if (impl_->device) {
        impl_->destroy_swapchain();
    }
    if (impl_->core_created_device && impl_->neg_iface && impl_->neg_iface->destroy_device) {
        impl_->neg_iface->destroy_device();
    }
    if (impl_->device && impl_->vkDestroyDevice) {
        impl_->vkDestroyDevice(impl_->device, nullptr);
    }
    if (impl_->surface && impl_->vkDestroySurfaceKHR) {
        impl_->vkDestroySurfaceKHR(impl_->instance, impl_->surface, nullptr);
    }
    if (impl_->instance && impl_->vkDestroyInstance) {
        impl_->vkDestroyInstance(impl_->instance, nullptr);
    }
#if defined(__ANDROID__)
    if (impl_->vk_lib) {
        dlclose(impl_->vk_lib);
    }
#endif
    impl_->vk_lib = nullptr;
    impl_->instance = VK_NULL_HANDLE;
    impl_->gpu = VK_NULL_HANDLE;
    impl_->device = VK_NULL_HANDLE;
    impl_->queue = VK_NULL_HANDLE;
    impl_->surface = VK_NULL_HANDLE;
    impl_->pending_image = VK_NULL_HANDLE;
    impl_->pending_wait_sems.clear();
    impl_->pending_cmds.clear();
    impl_->pending_signal_sem = VK_NULL_HANDLE;
    impl_->last_src_width = 0;
    impl_->last_src_height = 0;
    impl_->frame_ring_count = 0;
    impl_->logged_geometry = false;
    impl_->neg_iface = nullptr;
    impl_->core_created_device = false;
    impl_->active = false;
}

#else

struct VulkanPresenter::Impl {
    bool active = false;
    std::string driver_name = "headless";
};

VulkanPresenter::VulkanPresenter() : impl_(new Impl()) {}
VulkanPresenter::~VulkanPresenter() { delete impl_; }

bool VulkanPresenter::is_supported() const { return false; }
bool VulkanPresenter::is_active() const { return false; }
bool VulkanPresenter::has_image() const { return false; }
std::string VulkanPresenter::active_driver_name() const { return impl_->driver_name; }

bool VulkanPresenter::initialize(
    void*,
    uint32_t,
    uint32_t,
    const std::string& custom_driver_path,
    const retro_hw_render_context_negotiation_interface*,
    Ps2CoreLogFn log_fn,
    void* log_ud
) {
    impl_->driver_name = custom_driver_path.empty() ? "headless" : custom_driver_path;
    if (log_fn) {
        log_fn(PS2CORE_LOG_INFO, "VulkanPresenter running in headless mode.", log_ud);
    }
    return false;
}

bool VulkanPresenter::resize_surface(void*, uint32_t, uint32_t) { return false; }
void VulkanPresenter::set_target_aspect(float) {}
void* VulkanPresenter::get_hw_render_interface() { return nullptr; }
bool VulkanPresenter::present_frame(uint32_t, uint32_t) { return false; }
void VulkanPresenter::shutdown() {}

#endif

} // namespace slate::armsx2
