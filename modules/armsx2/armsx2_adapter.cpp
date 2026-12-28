#include "audio_sink_android.hpp"
#include "ps2core/libretro_min.h"
#include "ps2core/ps2core_api.h"
#include "vk_presenter.hpp"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
    #include <windows.h>
    using LibHandle = HMODULE;
    static LibHandle open_lib(const char* p) { return LoadLibraryA(p); }
    static void* get_sym(LibHandle h, const char* s) { return reinterpret_cast<void*>(GetProcAddress(h, s)); }
    static void close_lib(LibHandle h) { FreeLibrary(h); }
#else
    #include <dirent.h>
    #include <dlfcn.h>
    #include <cerrno>
    #include <fcntl.h>
    #include <sys/stat.h>
    #include <unistd.h>
    using LibHandle = void*;
    static LibHandle open_lib(const char* p) { return dlopen(p, RTLD_NOW | RTLD_LOCAL); }
    static void* get_sym(LibHandle h, const char* s) { return dlsym(h, s); }
    static void close_lib(LibHandle h) { dlclose(h); }
#endif

namespace {

using SafOpenFn = int (*)(const char* uri, int write_mode);
static SafOpenFn g_saf_open_fn = nullptr;

namespace fs = std::filesystem;

struct RetroFnTable {
    void (*set_environment)(retro_environment_t) = nullptr;
    void (*set_video_refresh)(retro_video_refresh_t) = nullptr;
    void (*set_audio_sample)(retro_audio_sample_t) = nullptr;
    void (*set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
    void (*set_input_poll)(retro_input_poll_t) = nullptr;
    void (*set_input_state)(retro_input_state_t) = nullptr;
    void (*init)(void) = nullptr;
    void (*deinit)(void) = nullptr;
    void (*get_system_info)(retro_system_info*) = nullptr;
    void (*get_system_av_info)(retro_system_av_info*) = nullptr;
    bool (*load_game)(const retro_game_info*) = nullptr;
    void (*unload_game)(void) = nullptr;
    void (*reset)(void) = nullptr;
    void (*run)(void) = nullptr;
    size_t (*serialize_size)(void) = nullptr;
    bool (*serialize)(void*, size_t) = nullptr;
    bool (*unserialize)(const void*, size_t) = nullptr;
};

struct BridgeState;
static BridgeState* g_active_bridge = nullptr;

struct BridgeState {
    Ps2CoreHostCallbacks callbacks{};
    LibHandle handle = nullptr;
    RetroFnTable retro{};

    std::string libretro_path;
    std::string system_dir;
    std::string save_dir;
    std::string bios_dir;
    std::string savestate_dir;
    std::string active_driver = "system";
    std::unordered_map<std::string, std::string> core_options;

    Ps2CoreSurface surface{};
    Ps2Ds2State input[2]{};
    bool initialized = false;
    bool game_loaded = false;
    bool paused = false;
    bool options_dirty = false;
    bool hw_render_vulkan = false;
    bool saw_error_message = false;
    const retro_hw_render_context_negotiation_interface* vulkan_neg_iface = nullptr;
    retro_hw_render_callback hw_render_cb{};
    slate::armsx2::VulkanPresenter vk_presenter;
    slate::armsx2::AudioSink audio_sink;
    uint64_t frames_rendered = 0;
    uint64_t presented_frames = 0;
    float last_frame_ms = 16.67f;
    float measured_fps = 0.0f;
    double target_fps = 59.94;
    double sample_rate = 48000.0;
    std::chrono::steady_clock::time_point last_tick{};

    void log(Ps2CoreLogLevel lvl, const std::string& msg) const {
        if (callbacks.log) {
            callbacks.log(lvl, msg.c_str(), callbacks.user_data);
        }
    }
};

void retro_log_thunk(int level, const char* fmt, ...) {
    if (!g_active_bridge || !fmt) return;
    char buf[1024]{};
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf) - 1, fmt, args);
    va_end(args);

    Ps2CoreLogLevel lvl = PS2CORE_LOG_INFO;
    if (level == RETRO_LOG_DEBUG) lvl = PS2CORE_LOG_DEBUG;
    else if (level == RETRO_LOG_WARN) lvl = PS2CORE_LOG_WARN;
    else if (level == RETRO_LOG_ERROR) lvl = PS2CORE_LOG_ERROR;
    g_active_bridge->log(lvl, buf);
}

#if !defined(_WIN32)
struct SlateVfsFile {
    int fd = -1;
    std::string path;
};

const char* vfs_get_path(retro_vfs_file_handle* stream) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    return f ? f->path.c_str() : "";
}

bool is_saf_path(const char* path) {
    return path && (std::strncmp(path, "content://", 10) == 0 || std::strstr(path, "/slate_rom/") != nullptr);
}

int64_t fd_size_64(int fd) {
    struct stat st{};
    if (::fstat(fd, &st) == 0 && st.st_size > 0) {
        return static_cast<int64_t>(st.st_size);
    }
    const off_t cur = ::lseek(fd, 0, SEEK_CUR);
    const off_t end = ::lseek(fd, 0, SEEK_END);
    if (cur >= 0) ::lseek(fd, cur, SEEK_SET);
    return end >= 0 ? static_cast<int64_t>(end) : -1;
}

retro_vfs_file_handle* vfs_open(const char* path, unsigned mode, unsigned) {
    if (!path || path[0] == '\0') return nullptr;
    const bool wants_write = (mode & RETRO_VFS_FILE_ACCESS_WRITE) != 0;
    const bool wants_read = (mode & RETRO_VFS_FILE_ACCESS_READ) != 0;
    const bool keep_existing = (mode & RETRO_VFS_FILE_ACCESS_UPDATE_EXISTING) != 0;

    int fd = -1;
    if (is_saf_path(path)) {
        if (!g_saf_open_fn) return nullptr;
        fd = g_saf_open_fn(path, wants_write ? 1 : 0);
    } else {
        int flags = O_RDONLY;
        if (wants_read && wants_write) {
            flags = O_RDWR | (keep_existing ? 0 : (O_CREAT | O_TRUNC));
        } else if (wants_write) {
            flags = O_WRONLY | O_CREAT | (keep_existing ? 0 : O_TRUNC);
        }
        fd = ::open(path, flags, 0666);
    }
    if (fd < 0) return nullptr;
    auto* f = new SlateVfsFile{fd, path};
    return reinterpret_cast<retro_vfs_file_handle*>(f);
}

int vfs_close(retro_vfs_file_handle* stream) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    if (!f) return -1;
    const int rc = ::close(f->fd);
    delete f;
    return rc;
}

int64_t vfs_size(retro_vfs_file_handle* stream) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    return f ? fd_size_64(f->fd) : -1;
}

int64_t vfs_tell(retro_vfs_file_handle* stream) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    if (!f) return -1;
    return static_cast<int64_t>(::lseek(f->fd, 0, SEEK_CUR));
}

int64_t vfs_seek(retro_vfs_file_handle* stream, int64_t offset, int seek_position) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    if (!f) return -1;
    const int whence = (seek_position == RETRO_VFS_SEEK_POSITION_CURRENT) ? SEEK_CUR
                     : (seek_position == RETRO_VFS_SEEK_POSITION_END)     ? SEEK_END
                                                                          : SEEK_SET;
    return static_cast<int64_t>(::lseek(f->fd, static_cast<off_t>(offset), whence));
}

int64_t vfs_read(retro_vfs_file_handle* stream, void* s, uint64_t len) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    if (!f || (!s && len > 0)) return -1;
    uint8_t* dst = static_cast<uint8_t*>(s);
    uint64_t total = 0;
    while (total < len) {
        const ssize_t n = ::read(f->fd, dst + total, static_cast<size_t>(len - total));
        if (n < 0) {
            if (errno == EINTR) continue;
            return total > 0 ? static_cast<int64_t>(total) : -1;
        }
        if (n == 0) break;
        total += static_cast<uint64_t>(n);
    }
    return static_cast<int64_t>(total);
}

int64_t vfs_write(retro_vfs_file_handle* stream, const void* s, uint64_t len) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    if (!f || (!s && len > 0)) return -1;
    const uint8_t* src = static_cast<const uint8_t*>(s);
    uint64_t total = 0;
    while (total < len) {
        const ssize_t n = ::write(f->fd, src + total, static_cast<size_t>(len - total));
        if (n < 0) {
            if (errno == EINTR) continue;
            return total > 0 ? static_cast<int64_t>(total) : -1;
        }
        total += static_cast<uint64_t>(n);
    }
    return static_cast<int64_t>(total);
}

int vfs_flush(retro_vfs_file_handle*) { return 0; }
int vfs_remove(const char* path) { return path ? ::unlink(path) : -1; }
int vfs_rename(const char* old_p, const char* new_p) {
    return (old_p && new_p) ? ::rename(old_p, new_p) : -1;
}

int64_t vfs_truncate(retro_vfs_file_handle* stream, int64_t length) {
    auto* f = reinterpret_cast<SlateVfsFile*>(stream);
    if (!f) return -1;
    return ::ftruncate(f->fd, static_cast<off_t>(length)) == 0 ? length : -1;
}

int vfs_stat(const char* path, int32_t* size) {
    if (!path || path[0] == '\0') return 0;
    if (is_saf_path(path)) {
        if (!g_saf_open_fn) return 0;
        const int fd = g_saf_open_fn(path, 0);
        if (fd < 0) return 0;
        if (size) {
            const int64_t sz = fd_size_64(fd);
            *size = sz >= 0 ? static_cast<int32_t>(sz) : 0;
        }
        ::close(fd);
        return RETRO_VFS_STAT_IS_VALID;
    }
    struct stat st{};
    if (::stat(path, &st) != 0) return 0;
    if (size) *size = static_cast<int32_t>(st.st_size);
    int flags = RETRO_VFS_STAT_IS_VALID;
    if (S_ISDIR(st.st_mode)) flags |= RETRO_VFS_STAT_IS_DIRECTORY;
    if (S_ISCHR(st.st_mode)) flags |= RETRO_VFS_STAT_IS_CHARACTER_SPECIAL;
    return flags;
}

int vfs_mkdir(const char* dir) {
    if (!dir || dir[0] == '\0') return -1;
    if (::mkdir(dir, 0775) == 0) return 0;
    return (errno == EEXIST) ? -2 : -1;
}

struct SlateVfsDir {
    DIR* dir = nullptr;
    struct dirent* entry = nullptr;
    std::string base;
    bool include_hidden = false;
};

retro_vfs_dir_handle* vfs_opendir(const char* dir, bool include_hidden) {
    if (!dir || is_saf_path(dir)) return nullptr;
    DIR* d = ::opendir(dir);
    if (!d) return nullptr;
    return reinterpret_cast<retro_vfs_dir_handle*>(new SlateVfsDir{d, nullptr, dir, include_hidden});
}

bool vfs_readdir(retro_vfs_dir_handle* dirstream) {
    auto* d = reinterpret_cast<SlateVfsDir*>(dirstream);
    if (!d || !d->dir) return false;
    while ((d->entry = ::readdir(d->dir)) != nullptr) {
        const char* name = d->entry->d_name;
        if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) continue;
        if (!d->include_hidden && name[0] == '.') continue;
        return true;
    }
    return false;
}

const char* vfs_dirent_get_name(retro_vfs_dir_handle* dirstream) {
    auto* d = reinterpret_cast<SlateVfsDir*>(dirstream);
    return (d && d->entry) ? d->entry->d_name : "";
}

bool vfs_dirent_is_dir(retro_vfs_dir_handle* dirstream) {
    auto* d = reinterpret_cast<SlateVfsDir*>(dirstream);
    if (!d || !d->entry) return false;
    if (d->entry->d_type == DT_DIR) return true;
    if (d->entry->d_type == DT_UNKNOWN) {
        struct stat st{};
        const std::string full = d->base + "/" + d->entry->d_name;
        return ::stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    }
    return false;
}

int vfs_closedir(retro_vfs_dir_handle* dirstream) {
    auto* d = reinterpret_cast<SlateVfsDir*>(dirstream);
    if (!d) return -1;
    const int rc = d->dir ? ::closedir(d->dir) : -1;
    delete d;
    return rc;
}

retro_vfs_interface kVfsV3 = {
    vfs_get_path,
    vfs_open,
    vfs_close,
    vfs_size,
    vfs_tell,
    vfs_seek,
    vfs_read,
    vfs_write,
    vfs_flush,
    vfs_remove,
    vfs_rename,
    vfs_truncate,
    vfs_stat,
    vfs_mkdir,
    vfs_opendir,
    vfs_readdir,
    vfs_dirent_get_name,
    vfs_dirent_is_dir,
    vfs_closedir
};
#endif

bool retro_env_cb(unsigned cmd, void* data) {
    BridgeState* b = g_active_bridge;
    if (!b) return false;
    const unsigned base_cmd = cmd & ~RETRO_ENVIRONMENT_EXPERIMENTAL;

    switch (base_cmd) {
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            if (!data) return false;
            *static_cast<const char**>(data) = b->system_dir.c_str();
            return true;

        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            if (!data) return false;
            *static_cast<const char**>(data) = b->save_dir.c_str();
            return true;

        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
            if (!data) return false;
            static_cast<retro_log_callback*>(data)->log = retro_log_thunk;
            return true;

        case RETRO_ENVIRONMENT_SET_MESSAGE: {
            if (!data) return false;
            const auto* m = static_cast<const retro_message*>(data);
            if (m->msg && m->msg[0] != '\0') {
                b->saw_error_message = true;
                b->log(PS2CORE_LOG_ERROR, std::string("ARMSX2: ") + m->msg);
            }
            return true;
        }

        case RETRO_ENVIRONMENT_SHUTDOWN:
            if (!b->saw_error_message) {
                b->saw_error_message = true;
                b->log(PS2CORE_LOG_ERROR, "ARMSX2 core requested shutdown (VM exited or failed to boot).");
            }
            return true;

#if !defined(_WIN32)
        case RETRO_ENVIRONMENT_GET_VFS_INTERFACE: {
            if (!data) return false;
            auto* info = static_cast<retro_vfs_interface_info*>(data);
            if (info->required_interface_version > 3u) {
                return false;
            }
            info->required_interface_version = 3u;
            info->iface = &kVfsV3;
            return true;
        }
#endif

        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            if (!data) return false;
            auto* var = static_cast<retro_variable*>(data);
            if (!var->key) return false;
            auto it = b->core_options.find(var->key);
            if (it == b->core_options.end()) return false;
            var->value = it->second.c_str();
            return true;
        }

        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            if (!data) return false;
            *static_cast<bool*>(data) = b->options_dirty;
            b->options_dirty = false;
            return true;

        case RETRO_ENVIRONMENT_SET_VARIABLES:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        case RETRO_ENVIRONMENT_SET_ROTATION:
            return true;

        case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
            if (!data) return false;
            *static_cast<unsigned*>(data) = 2;
            return true;

        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
            if (!data) return false;
            *static_cast<bool*>(data) = true;
            return true;

        case RETRO_ENVIRONMENT_GET_OVERSCAN:
            if (!data) return false;
            *static_cast<bool*>(data) = false;
            return true;

        case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
            return true;

        case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
            if (!data) return false;
            *static_cast<unsigned*>(data) = RETRO_HW_CONTEXT_VULKAN;
            return true;

        case RETRO_ENVIRONMENT_SET_HW_RENDER: {
            if (!data) return false;
            auto* cb = static_cast<retro_hw_render_callback*>(data);
            if (cb->context_type != RETRO_HW_CONTEXT_VULKAN) {
                return false;
            }
            b->hw_render_cb = *cb;
            b->hw_render_vulkan = true;
            b->log(PS2CORE_LOG_INFO, "Accepted Vulkan hw-render request from ARMSX2 core.");
            return true;
        }

        case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE: {
            if (!data) return false;
            auto* iface = static_cast<const retro_hw_render_context_negotiation_interface*>(data);
            if (iface->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN) {
                return false;
            }
            b->vulkan_neg_iface = iface;
            b->log(PS2CORE_LOG_INFO, "Registered Vulkan context negotiation interface (v" +
                std::to_string(iface->interface_version) + ").");
            return true;
        }

        case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT: {
            if (!data) return false;
            auto* iface = static_cast<retro_hw_render_context_negotiation_interface*>(data);
            if (iface->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN) {
                return false;
            }
            // ARMSX2 implements v1 create_device (no create_device2/create_instance).
            iface->interface_version = 1;
            return true;
        }

        case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE: {
            if (!data) return false;
            void* iface = b->vk_presenter.get_hw_render_interface();
            if (!iface) return false;
            *static_cast<void**>(data) = iface;
            return true;
        }

        default:
            return false;
    }
}

void retro_video_cb(const void* data, unsigned width, unsigned height, size_t) {
    BridgeState* b = g_active_bridge;
    if (!b) return;
    if (data == RETRO_HW_FRAME_BUFFER_VALID || data == nullptr) {
        if (b->vk_presenter.is_active()) {
            if (b->vk_presenter.present_frame(width, height)) {
                ++b->presented_frames;
            }
        }
    }
}

void retro_audio_sample_cb(int16_t left, int16_t right) {
    BridgeState* b = g_active_bridge;
    if (!b) return;
    const int16_t sample[2] = {left, right};
    b->audio_sink.write(sample, 1);
}

size_t retro_audio_batch_cb(const int16_t* data, size_t frames) {
    BridgeState* b = g_active_bridge;
    if (!b) return frames;
    return b->audio_sink.write(data, frames);
}

void retro_input_poll_cb(void) {}

int16_t retro_axis_from_float(float v) {
    const float clamped = std::clamp(v, -1.0f, 1.0f);
    return static_cast<int16_t>(clamped * 32767.0f);
}

int16_t retro_input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
    BridgeState* b = g_active_bridge;
    if (!b || port > 1) return 0;
    const Ps2Ds2State& st = b->input[port];

    if (device == RETRO_DEVICE_ANALOG) {
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT) {
            return (id == RETRO_DEVICE_ID_ANALOG_X) ? retro_axis_from_float(st.left_x)
                 : (id == RETRO_DEVICE_ID_ANALOG_Y) ? retro_axis_from_float(st.left_y)
                 : 0;
        }
        if (index == RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
            return (id == RETRO_DEVICE_ID_ANALOG_X) ? retro_axis_from_float(st.right_x)
                 : (id == RETRO_DEVICE_ID_ANALOG_Y) ? retro_axis_from_float(st.right_y)
                 : 0;
        }
        if (index == RETRO_DEVICE_INDEX_ANALOG_BUTTON) {
            if (id == RETRO_DEVICE_ID_JOYPAD_L2) return static_cast<int16_t>(st.l2_analog * 128);
            if (id == RETRO_DEVICE_ID_JOYPAD_R2) return static_cast<int16_t>(st.r2_analog * 128);
        }
        return 0;
    }

    if (device == RETRO_DEVICE_JOYPAD) {
        switch (id) {
            case RETRO_DEVICE_ID_JOYPAD_SELECT: return (st.buttons & PS2_BTN_SELECT) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_START:  return (st.buttons & PS2_BTN_START) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_UP:     return (st.buttons & PS2_BTN_UP) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_DOWN:   return (st.buttons & PS2_BTN_DOWN) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_LEFT:   return (st.buttons & PS2_BTN_LEFT) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return (st.buttons & PS2_BTN_RIGHT) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_B:      return (st.buttons & PS2_BTN_CROSS) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_A:      return (st.buttons & PS2_BTN_CIRCLE) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_Y:      return (st.buttons & PS2_BTN_SQUARE) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_X:      return (st.buttons & PS2_BTN_TRIANGLE) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_L:      return (st.buttons & PS2_BTN_L1) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_R:      return (st.buttons & PS2_BTN_R1) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_L2:     return (st.buttons & PS2_BTN_L2) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_R2:     return (st.buttons & PS2_BTN_R2) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_L3:     return (st.buttons & PS2_BTN_L3) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_R3:     return (st.buttons & PS2_BTN_R3) ? 1 : 0;
            default: return 0;
        }
    }
    return 0;
}

template <typename Fn>
bool bind_sym(LibHandle h, const char* name, Fn& out) {
    out = reinterpret_cast<Fn>(get_sym(h, name));
    return out != nullptr;
}

bool load_libretro_module(BridgeState& b, const std::string& path) {
    if (b.handle) {
        if (b.retro.deinit && b.initialized) b.retro.deinit();
        close_lib(b.handle);
        b.handle = nullptr;
        b.retro = {};
        b.initialized = false;
    }

    LibHandle h = open_lib(path.c_str());
    if (!h) {
        b.log(PS2CORE_LOG_ERROR, "Failed to open ARMSX2 libretro core: " + path);
        return false;
    }

    RetroFnTable r{};
    const bool ok =
        bind_sym(h, "retro_set_environment", r.set_environment) &&
        bind_sym(h, "retro_set_video_refresh", r.set_video_refresh) &&
        bind_sym(h, "retro_set_audio_sample", r.set_audio_sample) &&
        bind_sym(h, "retro_set_audio_sample_batch", r.set_audio_sample_batch) &&
        bind_sym(h, "retro_set_input_poll", r.set_input_poll) &&
        bind_sym(h, "retro_set_input_state", r.set_input_state) &&
        bind_sym(h, "retro_init", r.init) &&
        bind_sym(h, "retro_deinit", r.deinit) &&
        bind_sym(h, "retro_get_system_info", r.get_system_info) &&
        bind_sym(h, "retro_get_system_av_info", r.get_system_av_info) &&
        bind_sym(h, "retro_load_game", r.load_game) &&
        bind_sym(h, "retro_unload_game", r.unload_game) &&
        bind_sym(h, "retro_reset", r.reset) &&
        bind_sym(h, "retro_run", r.run) &&
        bind_sym(h, "retro_serialize_size", r.serialize_size) &&
        bind_sym(h, "retro_serialize", r.serialize) &&
        bind_sym(h, "retro_unserialize", r.unserialize);

    if (!ok) {
        b.log(PS2CORE_LOG_ERROR, "Missing required retro_* exports in: " + path);
        close_lib(h);
        return false;
    }

    b.handle = h;
    b.retro = r;
    b.libretro_path = path;
    return true;
}

std::string state_slot_path(const BridgeState& b, int32_t slot) {
    fs::path dir = b.savestate_dir.empty() ? fs::path(b.save_dir) : fs::path(b.savestate_dir);
    return (dir / ("slot_" + std::to_string(slot) + ".state")).string();
}

} // namespace

struct Ps2CoreContext {
    BridgeState state;
};

namespace {

Ps2CoreStatus PS2CORE_CALL armsx2_get_info(Ps2CoreInfo* out_info) {
    if (!out_info) return PS2CORE_ERR_INVALID_ARG;
    out_info->abi_version = PS2CORE_ABI_VERSION;
    out_info->id = "armsx2";
    out_info->name = "ARMSX2 Modular Adapter";
    out_info->version = "0.2.0-git6812270";
    out_info->target_arch = "arm64-v8a";
    out_info->license = "GPL-3.0";
    out_info->capability_flags =
        PS2CORE_FLAG_NEEDS_BIOS |
        PS2CORE_FLAG_SUPPORTS_VULKAN |
        PS2CORE_FLAG_SUPPORTS_CUSTOM_DRIVER |
        PS2CORE_FLAG_SUPPORTS_SAVESTATES |
        PS2CORE_FLAG_SUPPORTS_RUMBLE;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_create(const Ps2CoreHostCallbacks* cbs, Ps2CoreContext** out_ctx) {
    if (!out_ctx) return PS2CORE_ERR_INVALID_ARG;
    auto ctx = std::make_unique<Ps2CoreContext>();
    if (cbs) ctx->state.callbacks = *cbs;
    ctx->state.core_options["armsx2_bios"] = "auto";
    *out_ctx = ctx.release();
    return PS2CORE_OK;
}

void PS2CORE_CALL armsx2_destroy(Ps2CoreContext* ctx) {
    if (!ctx) return;
    BridgeState& b = ctx->state;
    g_active_bridge = &b;
    if (b.game_loaded && b.retro.unload_game) {
        b.retro.unload_game();
        b.game_loaded = false;
    }
    if (b.initialized && b.retro.deinit) {
        b.retro.deinit();
        b.initialized = false;
    }
    if (b.handle) {
        close_lib(b.handle);
        b.handle = nullptr;
    }
    if (g_active_bridge == &b) g_active_bridge = nullptr;
    delete ctx;
}

Ps2CoreStatus PS2CORE_CALL armsx2_init(Ps2CoreContext* ctx, const Ps2CoreConfig* cfg) {
    if (!ctx || !cfg) return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;

    // ARMSX2 libretro expects <system_dir>/pcsx2/bios and <system_dir>/pcsx2/resources.
    b.bios_dir = cfg->bios_dir ? cfg->bios_dir : "";
    b.savestate_dir = cfg->savestate_dir ? cfg->savestate_dir : "";
    if (!b.bios_dir.empty()) {
        std::error_code ec;
        fs::path bios_p(b.bios_dir);
        if (bios_p.filename() == "bios" && bios_p.parent_path().filename() == "pcsx2") {
            b.system_dir = bios_p.parent_path().parent_path().string();
        } else {
            b.system_dir = bios_p.parent_path().empty() ? "." : bios_p.parent_path().string();
        }
        fs::create_directories(fs::path(b.system_dir) / "pcsx2" / "bios", ec);
        fs::create_directories(fs::path(b.system_dir) / "pcsx2" / "resources", ec);
    }
    b.save_dir = cfg->memcard_dir ? cfg->memcard_dir : b.system_dir;
    if (!b.savestate_dir.empty()) {
        std::error_code ec;
        fs::create_directories(b.savestate_dir, ec);
    }

    if (cfg->custom_vulkan_driver_path && cfg->custom_vulkan_driver_path[0] != '\0') {
        b.active_driver = cfg->custom_vulkan_driver_path;
        b.core_options["slate_custom_vulkan_driver"] = b.active_driver;
        b.log(PS2CORE_LOG_INFO, "Configured custom Vulkan driver: " + b.active_driver);
    } else {
        b.active_driver = "system";
    }

    const std::string scale_opt = std::to_string(static_cast<int>(std::max(1.0f, cfg->resolution_scale)));
    b.core_options["armsx2_upscale_multiplier"] = scale_opt;
    b.core_options["armsx2_widescreen"] = cfg->widescreen_patch ? "enabled" : "disabled";
    b.core_options["armsx2_widescreen_patches"] = cfg->widescreen_patch ? "enabled" : "disabled";
    b.core_options["armsx2_vu1_thread"] = "on";
    b.core_options["armsx2_instant_vu1"] = "enabled";
    b.core_options["armsx2_hw_download_mode"] = "Unsynchronized";
    b.core_options["armsx2_blending_accuracy"] = "Basic";
    b.core_options["armsx2_dithering"] = "Off";
    b.core_options["armsx2_fast_boot"] = "enabled";
    b.vk_presenter.set_target_aspect(cfg->widescreen_patch ? (16.0f / 9.0f) : (4.0f / 3.0f));

    // Locate `armsx2_libretro.so` from explicit option or next to this adapter module.
    std::string target = b.core_options.count("libretro_core_path")
        ? b.core_options["libretro_core_path"]
        : "armsx2_libretro.so";

    if (!load_libretro_module(b, target)) {
        return PS2CORE_ERR_INTERNAL;
    }

    g_active_bridge = &b;
    b.retro.set_environment(retro_env_cb);
    b.retro.set_video_refresh(retro_video_cb);
    b.retro.set_audio_sample(retro_audio_sample_cb);
    b.retro.set_audio_sample_batch(retro_audio_batch_cb);
    b.retro.set_input_poll(retro_input_poll_cb);
    b.retro.set_input_state(retro_input_state_cb);
    b.retro.init();
    b.initialized = true;
    b.last_tick = std::chrono::steady_clock::now();

    retro_system_info sinfo{};
    b.retro.get_system_info(&sinfo);
    b.log(PS2CORE_LOG_INFO, std::string("Initialized libretro core: ") +
        (sinfo.library_name ? sinfo.library_name : "ARMSX2"));
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_set_surface(Ps2CoreContext* ctx, const Ps2CoreSurface* surface) {
    if (!ctx || !surface) return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;
    b.surface = *surface;
    if (b.vk_presenter.is_active()) {
        if (surface->native_window && surface->width > 0 && surface->height > 0) {
            b.vk_presenter.resize_surface(surface->native_window, surface->width, surface->height);
        } else if (!surface->native_window) {
            if (b.hw_render_cb.context_destroy) {
                g_active_bridge = &b;
                b.hw_render_cb.context_destroy();
            }
            b.vk_presenter.shutdown();
        }
    } else if (b.game_loaded && b.hw_render_vulkan && surface->native_window &&
               surface->width > 0 && surface->height > 0) {
        if (b.vk_presenter.initialize(
                surface->native_window,
                surface->width,
                surface->height,
                b.active_driver == "system" ? "" : b.active_driver,
                b.vulkan_neg_iface,
                b.callbacks.log,
                b.callbacks.user_data
            )) {
            if (b.hw_render_cb.context_reset) {
                g_active_bridge = &b;
                b.hw_render_cb.context_reset();
            }
        }
    }
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_load_game(Ps2CoreContext* ctx, const char* rom_path) {
    if (!ctx || !rom_path || rom_path[0] == '\0') return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;
    if (!b.initialized || !b.retro.load_game) return PS2CORE_ERR_NOT_INITIALIZED;

    g_active_bridge = &b;
    retro_game_info ginfo{};
    ginfo.path = rom_path;
    if (!b.retro.load_game(&ginfo)) {
        b.log(PS2CORE_LOG_ERROR, std::string("ARMSX2 core failed to load ROM: ") + rom_path);
        return PS2CORE_ERR_ROM_OPEN;
    }

    retro_system_av_info av{};
    if (b.retro.get_system_av_info) {
        b.retro.get_system_av_info(&av);
        if (av.timing.fps > 1.0) b.target_fps = av.timing.fps;
        if (av.timing.sample_rate > 1000.0) b.sample_rate = av.timing.sample_rate;
    }

    // Bring up shared Vulkan context + swapchain and fire context_reset so ARMSX2 unblocks MTGS.
    if (b.hw_render_vulkan && b.surface.native_window && b.surface.width > 0 && b.surface.height > 0) {
        if (b.vk_presenter.initialize(
                b.surface.native_window,
                b.surface.width,
                b.surface.height,
                b.active_driver == "system" ? "" : b.active_driver,
                b.vulkan_neg_iface,
                b.callbacks.log,
                b.callbacks.user_data
            )) {
            if (b.hw_render_cb.context_reset) {
                b.hw_render_cb.context_reset();
            }
        }
    } else if (b.hw_render_vulkan) {
        b.log(PS2CORE_LOG_ERROR, "Vulkan requested but ANativeWindow surface is not ready (" +
            std::to_string(b.surface.width) + "x" + std::to_string(b.surface.height) + ").");
    }

    if (!b.audio_sink.open(static_cast<int32_t>(b.sample_rate))) {
        b.log(PS2CORE_LOG_WARN, "Failed to open AAudio output stream.");
    }

    b.game_loaded = true;
    b.paused = false;
    b.saw_error_message = false;
    b.frames_rendered = 0;
    b.presented_frames = 0;
    b.measured_fps = 0.0f;
    b.last_tick = std::chrono::steady_clock::now();
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_unload_game(Ps2CoreContext* ctx) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;
    b.audio_sink.close();
    // Unload BEFORE destroying VkDevice/VkInstance so ARMSX2 flushes memory cards
    // and cleanly joins its CPU + MTGS threads while Vulkan handles are still valid.
    if (b.game_loaded && b.retro.unload_game) {
        g_active_bridge = &b;
        b.retro.unload_game();
        b.game_loaded = false;
    }
    if (b.vk_presenter.is_active()) {
        if (b.hw_render_cb.context_destroy) {
            g_active_bridge = &b;
            b.hw_render_cb.context_destroy();
        }
        b.vk_presenter.shutdown();
    }
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_set_paused(Ps2CoreContext* ctx, int32_t paused) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    ctx->state.paused = (paused != 0);
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_reset(Ps2CoreContext* ctx) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;
    if (!b.game_loaded || !b.retro.reset) return PS2CORE_ERR_NOT_INITIALIZED;
    g_active_bridge = &b;
    b.retro.reset();
    b.saw_error_message = false;
    b.frames_rendered = 0;
    b.presented_frames = 0;
    b.measured_fps = 0.0f;
    b.last_tick = std::chrono::steady_clock::now();
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_run_frame(Ps2CoreContext* ctx) {
    if (!ctx) return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;
    if (!b.initialized) return PS2CORE_ERR_NOT_INITIALIZED;
    if (!b.game_loaded || b.paused) return PS2CORE_OK;

    g_active_bridge = &b;
    b.retro.run();
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float, std::milli>(now - b.last_tick).count();
    b.last_tick = now;
    if (dt > 0.5f && dt < 2000.0f) {
        b.last_frame_ms = dt;
        const float inst_fps = std::min(120.0f, 1000.0f / dt);
        b.measured_fps = (b.measured_fps <= 0.0f) ? inst_fps : (b.measured_fps * 0.85f + inst_fps * 0.15f);
    }
    ++b.frames_rendered;
    if (b.frames_rendered == 60 && !b.saw_error_message &&
        (b.presented_frames == 0 || !b.vk_presenter.has_image())) {
        b.log(PS2CORE_LOG_ERROR,
            "60f: pres=" + std::to_string(b.presented_frames) +
            " hw_vk=" + std::to_string(b.hw_render_vulkan ? 1 : 0) +
            " vk_act=" + std::to_string(b.vk_presenter.is_active() ? 1 : 0) +
            " img=" + std::to_string(b.vk_presenter.has_image() ? 1 : 0) +
            " surf=" + std::to_string(b.surface.width) + "x" + std::to_string(b.surface.height));
    }
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_set_input(Ps2CoreContext* ctx, uint32_t port, const Ps2Ds2State* st) {
    if (!ctx || !st || port > 1) return PS2CORE_ERR_INVALID_ARG;
    ctx->state.input[port] = *st;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_set_option(Ps2CoreContext* ctx, const char* key, const char* value) {
    if (!ctx || !key || !value) return PS2CORE_ERR_INVALID_ARG;
    if (std::strcmp(key, "slate_saf_opener") == 0) {
        const auto addr = static_cast<uintptr_t>(std::strtoull(value, nullptr, 10));
        g_saf_open_fn = reinterpret_cast<SafOpenFn>(addr);
        return PS2CORE_OK;
    }
    ctx->state.core_options[key] = value;
    ctx->state.options_dirty = true;
    return PS2CORE_OK;
}

Ps2CoreStatus PS2CORE_CALL armsx2_save_state(Ps2CoreContext* ctx, int32_t slot) {
    if (!ctx || slot < 0 || slot > 9) return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;
    if (!b.game_loaded || !b.retro.serialize_size || !b.retro.serialize) {
        return PS2CORE_ERR_NOT_INITIALIZED;
    }
    g_active_bridge = &b;
    const size_t sz = b.retro.serialize_size();
    if (sz == 0) return PS2CORE_ERR_INTERNAL;
    std::vector<uint8_t> buf(sz);
    if (!b.retro.serialize(buf.data(), buf.size())) return PS2CORE_ERR_INTERNAL;

    const std::string path = state_slot_path(b, slot);
    std::ofstream out(path, std::ios::binary);
    if (!out) return PS2CORE_ERR_INTERNAL;
    out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return out.good() ? PS2CORE_OK : PS2CORE_ERR_INTERNAL;
}

Ps2CoreStatus PS2CORE_CALL armsx2_load_state(Ps2CoreContext* ctx, int32_t slot) {
    if (!ctx || slot < 0 || slot > 9) return PS2CORE_ERR_INVALID_ARG;
    BridgeState& b = ctx->state;
    if (!b.game_loaded || !b.retro.unserialize) {
        return PS2CORE_ERR_NOT_INITIALIZED;
    }
    const std::string path = state_slot_path(b, slot);
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return PS2CORE_ERR_INTERNAL;
    const auto sz = static_cast<size_t>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(sz);
    if (!in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz))) {
        return PS2CORE_ERR_INTERNAL;
    }
    g_active_bridge = &b;
    return b.retro.unserialize(buf.data(), buf.size()) ? PS2CORE_OK : PS2CORE_ERR_INTERNAL;
}

Ps2CoreStatus PS2CORE_CALL armsx2_get_telemetry(Ps2CoreContext* ctx, Ps2CoreTelemetry* out_tel) {
    if (!ctx || !out_tel) return PS2CORE_ERR_INVALID_ARG;
    const BridgeState& b = ctx->state;
    out_tel->frames_rendered = b.frames_rendered;
    out_tel->frame_time_ms = b.last_frame_ms;
    out_tel->fps = b.paused ? 0.0f : (b.measured_fps > 0.0f ? b.measured_fps : static_cast<float>(b.target_fps));
    out_tel->speed_percent = (b.paused || b.target_fps <= 1.0)
        ? 0.0f
        : static_cast<float>((out_tel->fps / b.target_fps) * 100.0);
    out_tel->active_driver = b.active_driver.c_str();
    return PS2CORE_OK;
}

const Ps2CoreVTable kVTable = {
    PS2CORE_ABI_VERSION,
    armsx2_get_info,
    armsx2_create,
    armsx2_destroy,
    armsx2_init,
    armsx2_set_surface,
    armsx2_load_game,
    armsx2_unload_game,
    armsx2_set_paused,
    armsx2_reset,
    armsx2_run_frame,
    armsx2_set_input,
    armsx2_set_option,
    armsx2_save_state,
    armsx2_load_state,
    armsx2_get_telemetry
};

} // namespace

extern "C" PS2CORE_EXPORT const Ps2CoreVTable* PS2CORE_CALL ps2core_get_vtable(void) {
    return &kVTable;
}
