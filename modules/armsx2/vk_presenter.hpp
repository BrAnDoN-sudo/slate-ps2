#pragma once

#include <cstdint>
#include <string>

#include "ps2core/libretro_min.h"
#include "ps2core/ps2core_types.h"

namespace slate::armsx2 {

/*
 * Hosts the shared Vulkan context + Android swapchain presenter expected by
 * ARMSX2's `armsx2_libretro.so` (`VKLibretro` / `retro_hw_render_interface_vulkan`).
 *
 * On Android (`__ANDROID__`), loads `libvulkan.so` dynamically (or a user-supplied
 * custom Vulkan driver `.so` path for MaliSX2/Turnip), creates the shared
 * VkInstance & VkSurfaceKHR from ANativeWindow*, calls ARMSX2's negotiation
 * `create_device`, builds the swapchain, exposes `retro_hw_render_interface_vulkan`,
 * and blits each rendered PS2 frame onto the screen.
 *
 * On non-Android/headless builds, stays inert so CTest verifies the bridge cleanly.
 */
class VulkanPresenter {
public:
    VulkanPresenter();
    ~VulkanPresenter();

    VulkanPresenter(const VulkanPresenter&) = delete;
    VulkanPresenter& operator=(const VulkanPresenter&) = delete;

    bool is_supported() const;
    bool is_active() const;
    bool has_image() const;

    bool initialize(
        void* native_window,
        uint32_t width,
        uint32_t height,
        const std::string& custom_driver_path,
        const retro_hw_render_context_negotiation_interface* neg_iface,
        Ps2CoreLogFn log_fn,
        void* log_ud
    );

    bool resize_surface(void* native_window, uint32_t width, uint32_t height);
    void set_target_aspect(float aspect);
    void* get_hw_render_interface();
    bool present_frame(uint32_t src_width = 0, uint32_t src_height = 0);
    void shutdown();

    std::string active_driver_name() const;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace slate::armsx2
