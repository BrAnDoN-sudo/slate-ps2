#include "ps2core/libretro_min.h"

#include <cstdint>
#include <cstring>
#include <string>

#if defined(_WIN32)
    #define RETRO_API __declspec(dllexport)
#else
    #define RETRO_API __attribute__((visibility("default")))
#endif

namespace {

retro_environment_t g_env = nullptr;
retro_input_poll_t g_poll = nullptr;
retro_input_state_t g_input = nullptr;
std::string g_sys_dir;
std::string g_driver_opt;
int32_t g_state_counter = 0;
int16_t g_last_cross = 0;
int16_t g_last_lx = 0;
int16_t g_last_l2 = 0;
bool g_initialized = false;

} // namespace

extern "C" {

RETRO_API void retro_set_environment(retro_environment_t cb) { g_env = cb; }
RETRO_API void retro_set_video_refresh(retro_video_refresh_t) {}
RETRO_API void retro_set_audio_sample(retro_audio_sample_t) {}
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t) {}
RETRO_API void retro_set_input_poll(retro_input_poll_t cb) { g_poll = cb; }
RETRO_API void retro_set_input_state(retro_input_state_t cb) { g_input = cb; }

RETRO_API void retro_init(void) {
    g_initialized = true;
    if (g_env) {
        const char* sys = nullptr;
        if (g_env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &sys) && sys) {
            g_sys_dir = sys;
        }
        retro_variable v{"slate_custom_vulkan_driver", nullptr};
        if (g_env(RETRO_ENVIRONMENT_GET_VARIABLE, &v) && v.value) {
            g_driver_opt = v.value;
        }
    }
}

RETRO_API void retro_deinit(void) {
    g_initialized = false;
    g_state_counter = 0;
}

RETRO_API void retro_get_system_info(struct retro_system_info* info) {
    if (!info) return;
    info->library_name = "Mock ARMSX2";
    info->library_version = "0.2.0-test";
    info->valid_extensions = "iso|chd|cso|bin|elf";
    info->need_fullpath = true;
    info->block_extract = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info* info) {
    if (!info) return;
    info->geometry = {640, 448, 1280, 896, 4.0f / 3.0f};
    info->timing = {59.94, 48000.0};
}

RETRO_API bool retro_load_game(const struct retro_game_info* game) {
    if (!g_initialized || !game || !game->path || game->path[0] == '\0') return false;
    if (g_env) {
        unsigned preferred = 0;
        if (!g_env(RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER, &preferred) || preferred != RETRO_HW_CONTEXT_VULKAN) {
            return false;
        }
        static retro_hw_render_callback hw{};
        hw.context_type = RETRO_HW_CONTEXT_VULKAN;
        hw.version_major = 1;
        hw.version_minor = 1;
        if (!g_env(RETRO_ENVIRONMENT_SET_HW_RENDER, &hw)) {
            return false;
        }
        static retro_hw_render_context_negotiation_interface neg{
            RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN,
            RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN_VERSION
        };
        if (!g_env(RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT, &neg) ||
            neg.interface_version < 1) {
            return false;
        }
        neg.interface_version = RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN_VERSION;
        if (!g_env(RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE, &neg)) {
            return false;
        }
    }
    return true;
}

RETRO_API void retro_unload_game(void) {}
RETRO_API void retro_reset(void) { g_state_counter = 0; }

RETRO_API void retro_run(void) {
    if (g_poll) g_poll();
    if (g_input) {
        g_last_cross = g_input(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B);
        g_last_lx = g_input(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X);
        g_last_l2 = g_input(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_BUTTON, RETRO_DEVICE_ID_JOYPAD_L2);
    }
    g_state_counter += (g_last_cross ? 10 : 1) + (g_last_lx > 10000 ? 100 : 0) + (g_last_l2 > 1000 ? 1000 : 0);
}

RETRO_API size_t retro_serialize_size(void) { return sizeof(int32_t); }

RETRO_API bool retro_serialize(void* data, size_t size) {
    if (!data || size < sizeof(int32_t)) return false;
    std::memcpy(data, &g_state_counter, sizeof(int32_t));
    return true;
}

RETRO_API bool retro_unserialize(const void* data, size_t size) {
    if (!data || size < sizeof(int32_t)) return false;
    std::memcpy(&g_state_counter, data, sizeof(int32_t));
    return true;
}

} // extern "C"
