#include "ps2core/ps2core_api.h"
#include "slate/bios_validator.hpp"
#include "slate/ds2_layout.hpp"
#include "slate/rom_scanner.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#if defined(SLATE_LINUX_GUI)
    #include <SDL2/SDL.h>
    #include <SDL2/SDL_vulkan.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr const char* kVersion = "1.0.0";

void PS2CORE_CALL on_log(Ps2CoreLogLevel level, const char* msg, void*) {
    if (!msg) return;
    const char* tag = "INFO";
    if (level == PS2CORE_LOG_DEBUG) tag = "DEBUG";
    else if (level == PS2CORE_LOG_WARN) tag = "WARN";
    else if (level == PS2CORE_LOG_ERROR) tag = "ERROR";
    std::cerr << "[core:" << tag << "] " << msg << "\n";
}

void PS2CORE_CALL on_rumble(float, float, void*) {}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

fs::path exe_directory(const char* argv0) {
    std::error_code ec;
    fs::path self = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !self.empty()) return self.parent_path();
    if (argv0 && argv0[0] != '\0') {
        fs::path p(argv0);
        if (p.has_parent_path()) return fs::absolute(p.parent_path(), ec);
    }
    return fs::current_path(ec);
}

fs::path xdg_data_root() {
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && xdg[0] != '\0') return fs::path(xdg) / "slate-ps2";
    const char* home = std::getenv("HOME");
    if (home && home[0] != '\0') return fs::path(home) / ".local" / "share" / "slate-ps2";
    return fs::current_path() / ".slate-ps2";
}

void ensure_data_layout(const fs::path& exe_dir, const fs::path& data_root) {
    std::error_code ec;
    fs::create_directories(data_root / "system" / "pcsx2" / "bios", ec);
    fs::create_directories(data_root / "system" / "pcsx2" / "resources", ec);
    fs::create_directories(data_root / "memcards", ec);
    fs::create_directories(data_root / "savestates", ec);
    fs::create_directories(data_root / "cache", ec);

    // Copy bundled pcsx2/resources/ on first launch if present alongside the binary.
    const fs::path bundled_res = exe_dir / "pcsx2" / "resources";
    const fs::path target_res = data_root / "system" / "pcsx2" / "resources";
    if (fs::is_directory(bundled_res, ec)) {
        const bool target_empty = fs::is_empty(target_res, ec);
        if (target_empty) {
            fs::copy(bundled_res, target_res,
                fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        }
    }
}

bool is_bios_sidecar(const fs::path& p) {
    const std::string ext = to_lower(p.extension().string());
    return ext == ".mec" || ext == ".nvm" || ext == ".idx";
}

bool has_valid_bios(const fs::path& bios_dir, std::string* out_name = nullptr) {
    std::error_code ec;
    if (!fs::is_directory(bios_dir, ec)) return false;
    for (const auto& entry : fs::directory_iterator(bios_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (is_bios_sidecar(entry.path())) continue;
        const auto res = slate::validate_bios_file(entry.path().string());
        if (res.status == slate::BiosStatus::Valid || res.status == slate::BiosStatus::Warning) {
            if (out_name) *out_name = entry.path().filename().string();
            return true;
        }
    }
    return false;
}

bool import_bios_file(const fs::path& src, const fs::path& bios_dir, std::string& out_msg) {
    const auto res = slate::validate_bios_file(src.string());
    if (res.status == slate::BiosStatus::Invalid) {
        out_msg = "Invalid PS2 BIOS file: " + res.message;
        return false;
    }
    std::error_code ec;
    fs::create_directories(bios_dir, ec);
    const fs::path dst = bios_dir / src.filename();
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        out_msg = "Failed to copy BIOS file: " + ec.message();
        return false;
    }
    out_msg = "Imported " + src.filename().string() + " (" + res.region + " " + res.version +
              ", SHA-256: " + res.sha256.substr(0, 12) + "...) into " + bios_dir.string();
    return true;
}

std::string find_file_candidate(const std::vector<fs::path>& candidates) {
    std::error_code ec;
    for (const auto& c : candidates) {
        if (fs::is_regular_file(c, ec)) return c.string();
    }
    return {};
}

std::string find_default_adapter(const fs::path& exe_dir) {
    return find_file_candidate({
        exe_dir / "lib" / "libcore_armsx2.so",
        exe_dir / "libcore_armsx2.so",
        exe_dir / ".." / "modules" / "armsx2" / "libcore_armsx2.so",
        fs::current_path() / "lib" / "libcore_armsx2.so",
    });
}

std::string find_default_libretro(const fs::path& exe_dir) {
    return find_file_candidate({
        exe_dir / "lib" / "armsx2_libretro.so",
        exe_dir / "armsx2_libretro.so",
        exe_dir / "lib" / "libarmsx2_libretro.so",
        fs::current_path() / "lib" / "armsx2_libretro.so",
    });
}

struct LoadedCore {
    void* handle = nullptr;
    const Ps2CoreVTable* vt = nullptr;

    bool open(const std::string& path, std::string& err) {
        handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            const char* dl = dlerror();
            err = std::string("dlopen failed: ") + (dl ? dl : "unknown error");
            return false;
        }
        auto get_vt = reinterpret_cast<Ps2CoreGetVTableFn>(dlsym(handle, PS2CORE_ENTRYPOINT_SYMBOL));
        if (!get_vt) {
            err = "Core missing exported symbol: " PS2CORE_ENTRYPOINT_SYMBOL;
            close();
            return false;
        }
        vt = get_vt();
        if (!vt || vt->abi_version != PS2CORE_ABI_VERSION) {
            err = "Core ABI version mismatch (expected v" + std::to_string(PS2CORE_ABI_VERSION) + ").";
            close();
            return false;
        }
        return true;
    }

    void close() {
        if (handle) {
            dlclose(handle);
            handle = nullptr;
        }
        vt = nullptr;
    }

    ~LoadedCore() { close(); }
};

void print_usage() {
    std::cout
        << "SlatePS2 " << kVersion << " (Linux native SDL2 + Vulkan frontend)\n\n"
        << "Usage:\n"
        << "  slate-ps2                                    Launch desktop GUI (drag & drop ROM/BIOS or picker)\n"
        << "  slate-ps2 <rom.iso|chd|cso|bin|elf>          Launch directly into a PS2 ROM\n"
        << "  slate-ps2 --rom <path> [--core <so>] [--libretro <so>] [--widescreen] [--scale <1..4>]\n"
        << "  slate-ps2 --import-bios <path>               Validate and copy a PS2 BIOS into pcsx2/bios/\n"
        << "  slate-ps2 --validate-bios <path>             Inspect a PS2 BIOS file\n"
        << "  slate-ps2 --scan-roms <dir>                  List supported PS2 ROM files in a directory\n"
        << "  slate-ps2 --dump-default-layout              Print default DualShock 2 layout JSON\n"
        << "  slate-ps2 --headless --core <so> --frames N  Run headless core smoke test\n"
        << "  slate-ps2 --version                          Show version\n"
        << "  slate-ps2 --help                             Show this help\n";
}

int run_headless(const std::string& core_path, const std::string& rom_path, int frames) {
    LoadedCore core;
    std::string err;
    if (!core.open(core_path, err)) {
        std::cerr << err << "\n";
        return 2;
    }

    Ps2CoreInfo info{};
    core.vt->get_info(&info);
    std::cout << "Loaded core: " << info.name << " (" << info.id << " v" << info.version
              << ", arch=" << info.target_arch << ", license=" << info.license << ")\n";

    Ps2CoreHostCallbacks cbs{on_log, on_rumble, nullptr};
    Ps2CoreContext* ctx = nullptr;
    if (core.vt->create(&cbs, &ctx) != PS2CORE_OK || !ctx) {
        std::cerr << "Failed to create core context.\n";
        return 3;
    }

    Ps2CoreConfig cfg{};
    cfg.bios_dir = "./bios";
    cfg.memcard_dir = "./memcards";
    cfg.savestate_dir = "./savestates";
    cfg.cache_dir = "./cache";
    cfg.renderer = PS2CORE_RENDERER_VULKAN;
    cfg.resolution_scale = 1.0f;
    cfg.vsync_enabled = 1;
    cfg.frame_limit = 1;

    if (core.vt->init(ctx, &cfg) != PS2CORE_OK) {
        std::cerr << "Failed to initialize core.\n";
        core.vt->destroy(ctx);
        return 4;
    }

    if (core.vt->load_game(ctx, rom_path.empty() ? "diagnostic.iso" : rom_path.c_str()) != PS2CORE_OK) {
        std::cerr << "Failed to load game.\n";
        core.vt->destroy(ctx);
        return 5;
    }

    Ps2Ds2State ds2{};
    ds2.buttons = PS2_BTN_CROSS | PS2_BTN_START;
    ds2.left_x = 0.25f;
    core.vt->set_input(ctx, 0, &ds2);

    for (int i = 0; i < frames; ++i) {
        if (core.vt->run_frame(ctx) != PS2CORE_OK) {
            std::cerr << "run_frame failed at frame " << i << "\n";
            break;
        }
    }

    Ps2CoreTelemetry tel{};
    core.vt->get_telemetry(ctx, &tel);
    std::cout << "Headless run complete: frames=" << tel.frames_rendered
              << " fps=" << tel.fps << " driver=" << (tel.active_driver ? tel.active_driver : "?") << "\n";

    core.vt->unload_game(ctx);
    core.vt->destroy(ctx);
    return 0;
}

#if defined(SLATE_LINUX_GUI)

std::string trim_newline(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

std::string run_picker_cmd(const std::string& cmd) {
    FILE* pipe = ::popen(cmd.c_str(), "r");
    if (!pipe) return {};
    char buf[4096]{};
    std::string out;
    while (std::fgets(buf, sizeof(buf), pipe)) out += buf;
    const int rc = ::pclose(pipe);
    if (rc != 0) return {};
    return trim_newline(out);
}

std::string open_file_dialog(const std::string& title, const std::string& filter_glob, const std::string& filter_label) {
    if (std::system("command -v zenity >/dev/null 2>&1") == 0) {
        const std::string cmd = "zenity --file-selection --title='" + title +
            "' --file-filter='" + filter_label + " | " + filter_glob +
            "' --file-filter='All files | *' 2>/dev/null";
        return run_picker_cmd(cmd);
    }
    if (std::system("command -v kdialog >/dev/null 2>&1") == 0) {
        const std::string cmd = "kdialog --title '" + title + "' --getopenfilename . '" +
            filter_glob + " | " + filter_label + "' 2>/dev/null";
        return run_picker_cmd(cmd);
    }
    return {};
}

void show_info_dialog(const std::string& title, const std::string& message) {
    std::cerr << "[" << title << "] " << message << "\n";
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, title.c_str(), message.c_str(), nullptr);
}

void show_error_dialog(const std::string& title, const std::string& message) {
    std::cerr << "[" << title << "] " << message << "\n";
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), nullptr);
}

float apply_deadzone(float v, float dz = 0.12f) {
    const float av = std::fabs(v);
    if (av <= dz) return 0.0f;
    const float scaled = std::min(1.0f, (av - dz) / (1.0f - dz));
    return v < 0.0f ? -scaled : scaled;
}

Ps2Ds2State sample_input(SDL_GameController* pad) {
    Ps2Ds2State st{};
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    if (keys) {
        if (keys[SDL_SCANCODE_Z] || keys[SDL_SCANCODE_J]) st.buttons |= PS2_BTN_CROSS;
        if (keys[SDL_SCANCODE_X] || keys[SDL_SCANCODE_K]) st.buttons |= PS2_BTN_CIRCLE;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_U]) st.buttons |= PS2_BTN_SQUARE;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_I]) st.buttons |= PS2_BTN_TRIANGLE;
        if (keys[SDL_SCANCODE_Q]) st.buttons |= PS2_BTN_L1;
        if (keys[SDL_SCANCODE_E]) st.buttons |= PS2_BTN_R1;
        if (keys[SDL_SCANCODE_1]) { st.buttons |= PS2_BTN_L2; st.l2_analog = 255; }
        if (keys[SDL_SCANCODE_3]) { st.buttons |= PS2_BTN_R2; st.r2_analog = 255; }
        if (keys[SDL_SCANCODE_RETURN]) st.buttons |= PS2_BTN_START;
        if (keys[SDL_SCANCODE_BACKSPACE] || keys[SDL_SCANCODE_RSHIFT]) st.buttons |= PS2_BTN_SELECT;
        if (keys[SDL_SCANCODE_UP]) st.buttons |= PS2_BTN_UP;
        if (keys[SDL_SCANCODE_DOWN]) st.buttons |= PS2_BTN_DOWN;
        if (keys[SDL_SCANCODE_LEFT]) st.buttons |= PS2_BTN_LEFT;
        if (keys[SDL_SCANCODE_RIGHT]) st.buttons |= PS2_BTN_RIGHT;
        if (keys[SDL_SCANCODE_W]) st.left_y = -1.0f;
        if (keys[SDL_SCANCODE_S] && !keys[SDL_SCANCODE_LCTRL]) {
            // Note: Arrow keys drive D-pad; keep W/D/A/S fallback light without conflicting with Triangle/Square.
        }
    }

    if (pad) {
        auto btn = [&](SDL_GameControllerButton b) { return SDL_GameControllerGetButton(pad, b) != 0; };
        if (btn(SDL_CONTROLLER_BUTTON_A)) st.buttons |= PS2_BTN_CROSS;
        if (btn(SDL_CONTROLLER_BUTTON_B)) st.buttons |= PS2_BTN_CIRCLE;
        if (btn(SDL_CONTROLLER_BUTTON_X)) st.buttons |= PS2_BTN_SQUARE;
        if (btn(SDL_CONTROLLER_BUTTON_Y)) st.buttons |= PS2_BTN_TRIANGLE;
        if (btn(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) st.buttons |= PS2_BTN_L1;
        if (btn(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) st.buttons |= PS2_BTN_R1;
        if (btn(SDL_CONTROLLER_BUTTON_LEFTSTICK)) st.buttons |= PS2_BTN_L3;
        if (btn(SDL_CONTROLLER_BUTTON_RIGHTSTICK)) st.buttons |= PS2_BTN_R3;
        if (btn(SDL_CONTROLLER_BUTTON_BACK)) st.buttons |= PS2_BTN_SELECT;
        if (btn(SDL_CONTROLLER_BUTTON_START)) st.buttons |= PS2_BTN_START;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_UP)) st.buttons |= PS2_BTN_UP;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) st.buttons |= PS2_BTN_DOWN;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) st.buttons |= PS2_BTN_LEFT;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) st.buttons |= PS2_BTN_RIGHT;

        const float lx = apply_deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f);
        const float ly = apply_deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f);
        const float rx = apply_deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f);
        const float ry = apply_deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f);
        if (lx != 0.0f) st.left_x = lx;
        if (ly != 0.0f) st.left_y = ly;
        if (rx != 0.0f) st.right_x = rx;
        if (ry != 0.0f) st.right_y = ry;

        const int l2 = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        const int r2 = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        if (l2 > 0) {
            const uint8_t v = static_cast<uint8_t>(std::clamp(l2 * 255 / 32767, 0, 255));
            if (v > st.l2_analog) st.l2_analog = v;
            if (v > 90) st.buttons |= PS2_BTN_L2;
        }
        if (r2 > 0) {
            const uint8_t v = static_cast<uint8_t>(std::clamp(r2 * 255 / 32767, 0, 255));
            if (v > st.r2_analog) st.r2_analog = v;
            if (v > 90) st.buttons |= PS2_BTN_R2;
        }
    }
    return st;
}

int run_gui(
    const fs::path& exe_dir,
    std::string adapter_path,
    std::string libretro_path,
    std::string rom_path,
    float resolution_scale,
    bool widescreen
) {
    const fs::path data_root = xdg_data_root();
    ensure_data_layout(exe_dir, data_root);
    const fs::path bios_dir = data_root / "system" / "pcsx2" / "bios";
    const fs::path memcard_dir = data_root / "memcards";
    const fs::path savestate_dir = data_root / "savestates";
    const fs::path cache_dir = data_root / "cache";

    if (adapter_path.empty()) adapter_path = find_default_adapter(exe_dir);
    if (libretro_path.empty()) libretro_path = find_default_libretro(exe_dir);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 10;
    }

    // Check BIOS and prompt picker if missing.
    std::string active_bios;
    if (!has_valid_bios(bios_dir, &active_bios)) {
        const std::string picked = open_file_dialog(
            "Select PS2 BIOS Dump",
            "*.bin *.BIN *.rom *.ROM *.dump",
            "PS2 BIOS dumps"
        );
        if (!picked.empty()) {
            std::string msg;
            if (!import_bios_file(picked, bios_dir, msg)) {
                show_error_dialog("SlatePS2 BIOS Setup", msg);
                SDL_Quit();
                return 11;
            }
            show_info_dialog("SlatePS2 BIOS Setup", msg);
        } else {
            show_info_dialog(
                "SlatePS2 BIOS Required",
                "Place your own dumped PS2 BIOS inside:\n" + bios_dir.string() +
                "\n\nOr run: slate-ps2 --import-bios /path/to/bios.bin"
            );
            SDL_Quit();
            return 11;
        }
    }

    // Prompt for ROM if not supplied on the command line.
    if (rom_path.empty()) {
        rom_path = open_file_dialog(
            "Select PS2 Game Image",
            "*.iso *.ISO *.chd *.CHD *.cso *.CSO *.bin *.BIN *.cue *.CUE *.elf *.ELF",
            "PS2 Game Images"
        );
    }
    if (rom_path.empty()) {
        show_info_dialog(
            "SlatePS2",
            "No game image selected.\n\nLaunch with:\n  slate-ps2 /path/to/game.iso\nor drop a ROM onto the window."
        );
        SDL_Quit();
        return 0;
    }

    if (adapter_path.empty()) {
        show_error_dialog("SlatePS2", "Could not locate libcore_armsx2.so.");
        SDL_Quit();
        return 12;
    }

    SDL_Window* win = SDL_CreateWindow(
        "SlatePS2",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        widescreen ? 1280 : 960,
        720,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!win) {
        show_error_dialog("SlatePS2", std::string("SDL_CreateWindow (Vulkan) failed: ") + SDL_GetError());
        SDL_Quit();
        return 13;
    }

    LoadedCore core;
    std::string err;
    if (!core.open(adapter_path, err)) {
        show_error_dialog("SlatePS2", err);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 14;
    }

    Ps2CoreHostCallbacks cbs{on_log, on_rumble, nullptr};
    Ps2CoreContext* ctx = nullptr;
    if (core.vt->create(&cbs, &ctx) != PS2CORE_OK || !ctx) {
        show_error_dialog("SlatePS2", "Failed to create ARMSX2 core context.");
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 15;
    }

    if (!libretro_path.empty()) {
        core.vt->set_option(ctx, "libretro_core_path", libretro_path.c_str());
    }

    const std::string bios_str = bios_dir.string();
    const std::string mc_str = memcard_dir.string();
    const std::string ss_str = savestate_dir.string();
    const std::string cache_str = cache_dir.string();

    Ps2CoreConfig cfg{};
    cfg.bios_dir = bios_str.c_str();
    cfg.memcard_dir = mc_str.c_str();
    cfg.savestate_dir = ss_str.c_str();
    cfg.cache_dir = cache_str.c_str();
    cfg.renderer = PS2CORE_RENDERER_VULKAN;
    cfg.resolution_scale = std::clamp(resolution_scale, 1.0f, 4.0f);
    cfg.vsync_enabled = 1;
    cfg.frame_limit = 1;
    cfg.widescreen_patch = widescreen ? 1 : 0;

    if (core.vt->init(ctx, &cfg) != PS2CORE_OK) {
        show_error_dialog("SlatePS2", "Failed to initialize ARMSX2 core.\nEnsure armsx2_libretro.so is present.");
        core.vt->destroy(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 16;
    }

    int draw_w = 0, draw_h = 0;
    SDL_Vulkan_GetDrawableSize(win, &draw_w, &draw_h);
    Ps2CoreSurface surf{win, static_cast<uint32_t>(std::max(1, draw_w)), static_cast<uint32_t>(std::max(1, draw_h)), 60.0f};
    core.vt->set_surface(ctx, &surf);

    if (core.vt->load_game(ctx, rom_path.c_str()) != PS2CORE_OK) {
        show_error_dialog("SlatePS2", "Failed to load ROM:\n" + rom_path);
        core.vt->destroy(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 17;
    }

    SDL_GameController* pad = nullptr;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            pad = SDL_GameControllerOpen(i);
            if (pad) break;
        }
    }

    bool running = true;
    bool paused = false;
    bool fullscreen = false;
    bool show_fps = true;
    Uint64 last_title_ms = SDL_GetTicks64();
    const std::string game_title = fs::path(rom_path).stem().string();

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT:
                    running = false;
                    break;
                case SDL_WINDOWEVENT:
                    if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                        ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                        SDL_Vulkan_GetDrawableSize(win, &draw_w, &draw_h);
                        if (draw_w > 0 && draw_h > 0) {
                            surf.width = static_cast<uint32_t>(draw_w);
                            surf.height = static_cast<uint32_t>(draw_h);
                            core.vt->set_surface(ctx, &surf);
                        }
                    }
                    break;
                case SDL_CONTROLLERDEVICEADDED:
                    if (!pad && SDL_IsGameController(ev.cdevice.which)) {
                        pad = SDL_GameControllerOpen(ev.cdevice.which);
                    }
                    break;
                case SDL_CONTROLLERDEVICEREMOVED:
                    if (pad && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)) == ev.cdevice.which) {
                        SDL_GameControllerClose(pad);
                        pad = nullptr;
                    }
                    break;
                case SDL_KEYDOWN:
                    if (ev.key.repeat) break;
                    switch (ev.key.keysym.sym) {
                        case SDLK_ESCAPE:
                            running = false;
                            break;
                        case SDLK_p:
                            paused = !paused;
                            core.vt->set_paused(ctx, paused ? 1 : 0);
                            break;
                        case SDLK_F3:
                            show_fps = !show_fps;
                            if (!show_fps) {
                                SDL_SetWindowTitle(win, ("SlatePS2 — " + game_title).c_str());
                            }
                            break;
                        case SDLK_F5:
                            core.vt->save_state(ctx, 0);
                            break;
                        case SDLK_F7:
                            core.vt->load_state(ctx, 0);
                            break;
                        case SDLK_F11:
                            fullscreen = !fullscreen;
                            SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                            break;
                        default:
                            break;
                    }
                    break;
                case SDL_DROPFILE:
                    if (ev.drop.file) {
                        const std::string dropped = ev.drop.file;
                        SDL_free(ev.drop.file);
                        if (slate::is_supported_rom_extension(to_lower(fs::path(dropped).extension().string()))) {
                            core.vt->unload_game(ctx);
                            core.vt->load_game(ctx, dropped.c_str());
                        }
                    }
                    break;
                default:
                    break;
            }
        }

        if (!paused) {
            const Ps2Ds2State st = sample_input(pad);
            core.vt->set_input(ctx, 0, &st);
            core.vt->run_frame(ctx);
        } else {
            SDL_Delay(16);
        }

        const Uint64 now = SDL_GetTicks64();
        if (show_fps && now - last_title_ms >= 500) {
            last_title_ms = now;
            Ps2CoreTelemetry tel{};
            core.vt->get_telemetry(ctx, &tel);
            char title[256]{};
            std::snprintf(title, sizeof(title), "SlatePS2 — %s  |  %.1f FPS (%.0f%%)%s",
                game_title.c_str(), tel.fps, tel.speed_percent, paused ? " [PAUSED]" : "");
            SDL_SetWindowTitle(win, title);
        }
    }

    if (pad) SDL_GameControllerClose(pad);
    // Clean teardown order: unload game (flush Memory Cards & join threads) before destroying Vulkan surface.
    core.vt->unload_game(ctx);
    core.vt->destroy(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

#endif // SLATE_LINUX_GUI

} // namespace

int main(int argc, char** argv) {
    const fs::path exe_dir = exe_directory(argc > 0 ? argv[0] : nullptr);
    std::string core_path;
    std::string libretro_path;
    std::string rom_path;
    bool headless = false;
    bool widescreen = false;
    float resolution_scale = 1.0f;
    int frames = 5;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage();
            return 0;
        }
        if (arg == "--version" || arg == "-v") {
            std::cout << "SlatePS2 " << kVersion << "\n";
            return 0;
        }
        if (arg == "--dump-default-layout") {
            std::cout << slate::serialize_layout_json(slate::default_ds2_layout()) << "\n";
            return 0;
        }
        if (arg == "--validate-bios" && i + 1 < argc) {
            const auto res = slate::validate_bios_file(argv[++i]);
            std::cout << "File: " << res.file_name << "\n"
                      << "Status: " << (res.status == slate::BiosStatus::Valid ? "Valid"
                                     : res.status == slate::BiosStatus::Warning ? "Warning" : "Invalid") << "\n"
                      << "Size: " << res.file_size_bytes << " bytes\n"
                      << "Region: " << res.region << "\n"
                      << "Version: " << res.version << "\n"
                      << "SHA-256: " << res.sha256 << "\n"
                      << "Message: " << res.message << "\n";
            return res.status == slate::BiosStatus::Invalid ? 1 : 0;
        }
        if (arg == "--import-bios" && i + 1 < argc) {
            const fs::path data_root = xdg_data_root();
            ensure_data_layout(exe_dir, data_root);
            std::string msg;
            const bool ok = import_bios_file(argv[++i], data_root / "system" / "pcsx2" / "bios", msg);
            (ok ? std::cout : std::cerr) << msg << "\n";
            return ok ? 0 : 1;
        }
        if (arg == "--scan-roms" && i + 1 < argc) {
            const auto roms = slate::scan_rom_directory(argv[++i]);
            for (const auto& r : roms) {
                std::cout << r.title << " [" << (r.serial.empty() ? "unknown" : r.serial)
                          << "] (" << r.extension << ", " << r.size_bytes << " bytes)\n";
            }
            return 0;
        }
        if (arg == "--core" && i + 1 < argc) {
            core_path = argv[++i];
        } else if (arg == "--libretro" && i + 1 < argc) {
            libretro_path = argv[++i];
        } else if (arg == "--rom" && i + 1 < argc) {
            rom_path = argv[++i];
        } else if (arg == "--scale" && i + 1 < argc) {
            resolution_scale = std::strtof(argv[++i], nullptr);
        } else if (arg == "--widescreen") {
            widescreen = true;
        } else if (arg == "--headless") {
            headless = true;
        } else if (arg == "--frames" && i + 1 < argc) {
            frames = std::max(1, std::atoi(argv[++i]));
        } else if (!arg.empty() && arg[0] != '-' && rom_path.empty()) {
            rom_path = arg;
        }
    }

    if (headless) {
        if (core_path.empty()) core_path = find_default_adapter(exe_dir);
        return run_headless(core_path, rom_path, frames);
    }

#if defined(SLATE_LINUX_GUI)
    return run_gui(exe_dir, core_path, libretro_path, rom_path, resolution_scale, widescreen);
#else
    std::cerr << "SlatePS2 was built without SDL2/Vulkan GUI support. Use --headless or install libsdl2-dev libvulkan-dev.\n";
    return 1;
#endif
}
