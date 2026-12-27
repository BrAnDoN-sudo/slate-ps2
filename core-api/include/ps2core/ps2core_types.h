#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS2CORE_ABI_VERSION 1u

#if defined(_WIN32)
    #define PS2CORE_EXPORT __declspec(dllexport)
    #define PS2CORE_CALL __cdecl
#else
    #define PS2CORE_EXPORT __attribute__((visibility("default")))
    #define PS2CORE_CALL
#endif

typedef enum Ps2CoreStatus {
    PS2CORE_OK = 0,
    PS2CORE_ERR_INVALID_ARG = -1,
    PS2CORE_ERR_NOT_INITIALIZED = -2,
    PS2CORE_ERR_ALREADY_INITIALIZED = -3,
    PS2CORE_ERR_ABI_MISMATCH = -4,
    PS2CORE_ERR_BIOS_MISSING = -5,
    PS2CORE_ERR_BIOS_INVALID = -6,
    PS2CORE_ERR_ROM_OPEN = -7,
    PS2CORE_ERR_VIDEO_INIT = -8,
    PS2CORE_ERR_UNSUPPORTED = -9,
    PS2CORE_ERR_INTERNAL = -100
} Ps2CoreStatus;

typedef enum Ps2CoreLogLevel {
    PS2CORE_LOG_DEBUG = 0,
    PS2CORE_LOG_INFO = 1,
    PS2CORE_LOG_WARN = 2,
    PS2CORE_LOG_ERROR = 3
} Ps2CoreLogLevel;

typedef enum Ps2CoreBackendFlags {
    PS2CORE_FLAG_NEEDS_BIOS = 1u << 0,
    PS2CORE_FLAG_SUPPORTS_VULKAN = 1u << 1,
    PS2CORE_FLAG_SUPPORTS_GLES = 1u << 2,
    PS2CORE_FLAG_SUPPORTS_CUSTOM_DRIVER = 1u << 3,
    PS2CORE_FLAG_SUPPORTS_SAVESTATES = 1u << 4,
    PS2CORE_FLAG_SUPPORTS_RUMBLE = 1u << 5,
    PS2CORE_FLAG_SUPPORTS_PRESSURE = 1u << 6
} Ps2CoreBackendFlags;

typedef enum Ps2CoreRenderer {
    PS2CORE_RENDERER_AUTO = 0,
    PS2CORE_RENDERER_VULKAN = 1,
    PS2CORE_RENDERER_GLES = 2,
    PS2CORE_RENDERER_SOFTWARE = 3
} Ps2CoreRenderer;

/* Standard DualShock 2 digital button bitmask */
typedef enum Ps2Ds2Button {
    PS2_BTN_SELECT   = 1u << 0,
    PS2_BTN_L3       = 1u << 1,
    PS2_BTN_R3       = 1u << 2,
    PS2_BTN_START    = 1u << 3,
    PS2_BTN_UP       = 1u << 4,
    PS2_BTN_RIGHT    = 1u << 5,
    PS2_BTN_DOWN     = 1u << 6,
    PS2_BTN_LEFT     = 1u << 7,
    PS2_BTN_L2       = 1u << 8,
    PS2_BTN_R2       = 1u << 9,
    PS2_BTN_L1       = 1u << 10,
    PS2_BTN_R1       = 1u << 11,
    PS2_BTN_TRIANGLE = 1u << 12,
    PS2_BTN_CIRCLE   = 1u << 13,
    PS2_BTN_CROSS    = 1u << 14,
    PS2_BTN_SQUARE   = 1u << 15
} Ps2Ds2Button;

typedef struct Ps2Ds2State {
    uint32_t buttons;     /* Bitmask of Ps2Ds2Button */
    float left_x;         /* -1.0 (left) to +1.0 (right) */
    float left_y;         /* -1.0 (up)   to +1.0 (down) */
    float right_x;        /* -1.0 (left) to +1.0 (right) */
    float right_y;        /* -1.0 (up)   to +1.0 (down) */
    uint8_t l2_analog;    /* 0..255 */
    uint8_t r2_analog;    /* 0..255 */
    uint8_t reserved[2];
} Ps2Ds2State;

typedef struct Ps2CoreInfo {
    uint32_t abi_version;
    const char* id;            /* e.g. "armsx2", "pcsx2", "stub" */
    const char* name;          /* Display name */
    const char* version;       /* Core version string */
    const char* target_arch;   /* e.g. "arm64-v8a", "x86_64" */
    const char* license;       /* e.g. "GPL-3.0" */
    uint32_t capability_flags; /* Ps2CoreBackendFlags */
} Ps2CoreInfo;

typedef struct Ps2CoreSurface {
    void* native_window;       /* ANativeWindow* on Android, HWND on Windows, NULL for headless */
    uint32_t width;
    uint32_t height;
    float refresh_rate_hz;
} Ps2CoreSurface;

typedef struct Ps2CoreConfig {
    const char* bios_dir;
    const char* memcard_dir;
    const char* savestate_dir;
    const char* cache_dir;
    const char* custom_vulkan_driver_path; /* Optional path to MaliSX2/Turnip libvulkan .so */
    Ps2CoreRenderer renderer;
    float resolution_scale;    /* 1.0 = native, 1.5, 2.0, etc. */
    int32_t vsync_enabled;     /* 0 or 1 */
    int32_t frame_limit;       /* 0 or 1 */
    int32_t widescreen_patch;  /* 0 or 1 */
} Ps2CoreConfig;

typedef struct Ps2CoreTelemetry {
    float fps;
    float frame_time_ms;
    float speed_percent;
    uint64_t frames_rendered;
    const char* active_driver; /* e.g. "system", "MaliSX2", "Turnip", "stub" */
} Ps2CoreTelemetry;

typedef void (PS2CORE_CALL *Ps2CoreLogFn)(Ps2CoreLogLevel level, const char* message, void* user_data);
typedef void (PS2CORE_CALL *Ps2CoreRumbleFn)(float small_motor, float large_motor, void* user_data);

typedef struct Ps2CoreHostCallbacks {
    Ps2CoreLogFn log;
    Ps2CoreRumbleFn rumble;
    void* user_data;
} Ps2CoreHostCallbacks;

#ifdef __cplusplus
}
#endif
