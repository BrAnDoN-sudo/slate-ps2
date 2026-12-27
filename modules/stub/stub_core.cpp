#include "ps2core/ps2core_api.h"

#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>

struct Ps2CoreContext {
    Ps2CoreHostCallbacks callbacks{};
    Ps2CoreConfig owned_strings_cfg{};
    std::string bios_dir;
    std::string rom_path;
    std::string active_driver = "stub";
    Ps2CoreSurface surface{};
    Ps2Ds2State input{};
    std::unordered_map<std::string, std::string> options;
    bool initialized = false;
    bool game_loaded = false;
    bool paused = false;
    uint64_t frames = 0;
    float last_frame_ms = 16.67f;
    std::chrono::steady_clock::time_point last_tick{};

    void log(Ps2CoreLogLevel lvl, const char* msg) const {
        if (callbacks.log) {
            callbacks.log(lvl, msg, callbacks.user_data);
        }
    }
};

namespace {

Ps2CoreStatus PS2CORE_CALL stub_get_info(Ps2CoreInfo* out_info) {
    if (!out_info) return PS2CORE_ERR_INVALID_ARG;
    out_info->abi_version = PS2CORE_ABI_VERSION;
    out_info->id = "stub";
    out_info->name = "Slate Diagnostic Core";
    out_info->version = "0.1.0";
#if defined(__aarch64__) || defined(_M_ARM64)
    out_info->target_arch = "arm64-v8a";
#elif defined(__x86_64__) || defined(_M_X64)
    out_info->target_arch = "x86_64";
#else
    out_info->target_arch = "generic";
#endif
    out_info->license = "GPL-3.0";
    out_info->capability_flags =
        PS2CORE_FLAG_SUPPORTS_SAVESTATES |
        PS2CORE_FLAG_SUPPORTS_RUMBLE |
        PS2CORE_FLAG_SUPPORTS_CUSTOM_DRIVER;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_create(
    const Ps2CoreHostCallbacks* callbacks,
    Ps2CoreContext** out_ctx
) {
    if (!out_ctx) return PS2CORE_ERR_INVALID_ARG;
    auto ctx = std::make_unique<Ps2CoreContext>();
    if (callbacks) {
        ctx->callbacks = *callbacks;
    }
    ctx->log(PS2CORE_LOG_INFO, "Created Slate diagnostic core context.");
    *out_ctx = ctx.release();
    return PS2CORE_OK;
}

void PS2CORE_CALL stub_destroy(Ps2CoreContext* ctx) {
    delete ctx;
}

Ps2CoreStatus PS2CORE_CALL stub_init(Ps2CoreContext* ctx, const Ps2CoreConfig* config) {
    if (!ctx || !config) return PS2CORE_ERR_INVALID_ARG;
    ctx->bios_dir = config->bios_dir ? config->bios_dir : "";
    ctx->active_driver = (config->custom_vulkan_driver_path && config->custom_vulkan_driver_path[0] != '\0')
        ? config->custom_vulkan_driver_path
        : "stub";
    ctx->initialized = true;
    ctx->last_tick = std::chrono::steady_clock::now();
    ctx->log(PS2CORE_LOG_INFO, "Initialized stub core (ready to verify BIOS/ROM/input pipeline).");
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_set_surface(Ps2CoreContext* ctx, const Ps2CoreSurface* surface) {
    if (!ctx || !surface) return PS2CORE_ERR_INVALID_ARG;
    ctx->surface = *surface;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_load_game(Ps2CoreContext* ctx, const char* rom_path) {
    if (!ctx || !rom_path || rom_path[0] == '\0') return PS2CORE_ERR_INVALID_ARG;
    if (!ctx->initialized) return PS2CORE_ERR_NOT_INITIALIZED;
    ctx->rom_path = rom_path;
    ctx->game_loaded = true;
    ctx->paused = false;
    ctx->frames = 0;
    ctx->log(PS2CORE_LOG_INFO, "Diagnostic core mounted ROM path.");
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_unload_game(Ps2CoreContext* ctx) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    ctx->rom_path.clear();
    ctx->game_loaded = false;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_set_paused(Ps2CoreContext* ctx, int32_t paused) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    ctx->paused = (paused != 0);
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_reset(Ps2CoreContext* ctx) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    ctx->frames = 0;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_run_frame(Ps2CoreContext* ctx) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    if (!ctx->initialized) return PS2CORE_ERR_NOT_INITIALIZED;
    if (!ctx->game_loaded || ctx->paused) return PS2CORE_OK;

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float, std::milli>(now - ctx->last_tick).count();
    ctx->last_tick = now;
    ctx->last_frame_ms = (dt > 0.01f && dt < 1000.0f) ? dt : 16.67f;
    ++ctx->frames;

    if ((ctx->input.buttons & PS2_BTN_CROSS) != 0 && ctx->callbacks.rumble) {
        ctx->callbacks.rumble(0.25f, 0.0f, ctx->callbacks.user_data);
    }
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_set_input(Ps2CoreContext* ctx, uint32_t port, const Ps2Ds2State* state) {
    if (!ctx || !state || port > 1) return PS2CORE_ERR_INVALID_ARG;
    if (port == 0) {
        ctx->input = *state;
    }
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_set_option(Ps2CoreContext* ctx, const char* key, const char* value) {
    if (!ctx || !key || !value) return PS2CORE_ERR_INVALID_ARG;
    ctx->options[key] = value;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL stub_save_state(Ps2CoreContext* ctx, int32_t slot) {
    if (!ctx || slot < 0 || slot > 9) return PS2CORE_ERR_INVALID_ARG;
    return ctx->game_loaded ? PS2CORE_OK : PS2CORE_ERR_NOT_INITIALIZED;
}

Ps2CoreStatus PS2CORE_CALL stub_load_state(Ps2CoreContext* ctx, int32_t slot) {
    if (!ctx || slot < 0 || slot > 9) return PS2CORE_ERR_INVALID_ARG;
    return ctx->game_loaded ? PS2CORE_OK : PS2CORE_ERR_NOT_INITIALIZED;
}

Ps2CoreStatus PS2CORE_CALL stub_get_telemetry(Ps2CoreContext* ctx, Ps2CoreTelemetry* out_telemetry) {
    if (!ctx || !out_telemetry) return PS2CORE_ERR_INVALID_ARG;
    out_telemetry->frames_rendered = ctx->frames;
    out_telemetry->frame_time_ms = ctx->last_frame_ms;
    out_telemetry->fps = ctx->paused ? 0.0f : 60.0f;
    out_telemetry->speed_percent = ctx->paused ? 0.0f : 100.0f;
    out_telemetry->active_driver = ctx->active_driver.c_str();
    return PS2CORE_OK;
}

const Ps2CoreVTable kStubVTable = {
    PS2CORE_ABI_VERSION,
    stub_get_info,
    stub_create,
    stub_destroy,
    stub_init,
    stub_set_surface,
    stub_load_game,
    stub_unload_game,
    stub_set_paused,
    stub_reset,
    stub_run_frame,
    stub_set_input,
    stub_set_option,
    stub_save_state,
    stub_load_state,
    stub_get_telemetry
};

} // namespace

extern "C" PS2CORE_EXPORT const Ps2CoreVTable* PS2CORE_CALL ps2core_get_vtable(void) {
    return &kStubVTable;
}
