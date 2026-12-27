#include "ps2core/ps2core_api.h"
#include "slate/bios_validator.hpp"
#include "slate/config_store.hpp"
#include "slate/ds2_layout.hpp"
#include "slate/rom_scanner.hpp"

#include <iostream>
#include <string>

#if defined(_WIN32)
    #include <windows.h>
    using LibHandle = HMODULE;
    static LibHandle open_lib(const char* path) { return LoadLibraryA(path); }
    static void* get_sym(LibHandle h, const char* sym) { return reinterpret_cast<void*>(GetProcAddress(h, sym)); }
    static void close_lib(LibHandle h) { FreeLibrary(h); }
#else
    #include <dlfcn.h>
    using LibHandle = void*;
    static LibHandle open_lib(const char* path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
    static void* get_sym(LibHandle h, const char* sym) { return dlsym(h, sym); }
    static void close_lib(LibHandle h) { dlclose(h); }
#endif

namespace {

void PS2CORE_CALL host_log(Ps2CoreLogLevel level, const char* msg, void*) {
    const char* tag =
        (level == PS2CORE_LOG_ERROR) ? "ERROR" :
        (level == PS2CORE_LOG_WARN)  ? "WARN"  :
        (level == PS2CORE_LOG_DEBUG) ? "DEBUG" : "INFO";
    std::cout << "[" << tag << "] " << (msg ? msg : "") << "\n";
}

void print_usage() {
    std::cout
        << "SlatePS2 Desktop/Windows Host (Phase 1)\n"
        << "Usage:\n"
        << "  slate_host --core <path_to_core.dll/.so> [--bios-file <path>] [--rom <path>] [--frames N]\n"
        << "  slate_host --validate-bios <path>\n"
        << "  slate_host --scan-roms <dir>\n"
        << "  slate_host --dump-default-layout\n";
}

} // namespace

int main(int argc, char** argv) {
    std::string core_path;
    std::string bios_file;
    std::string rom_path;
    std::string rom_dir;
    bool dump_layout = false;
    int frames = 3;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--core" && i + 1 < argc) core_path = argv[++i];
        else if ((arg == "--bios-file" || arg == "--validate-bios") && i + 1 < argc) bios_file = argv[++i];
        else if (arg == "--rom" && i + 1 < argc) rom_path = argv[++i];
        else if (arg == "--scan-roms" && i + 1 < argc) rom_dir = argv[++i];
        else if (arg == "--frames" && i + 1 < argc) frames = std::stoi(argv[++i]);
        else if (arg == "--dump-default-layout") dump_layout = true;
        else if (arg == "--help" || arg == "-h") { print_usage(); return 0; }
    }

    if (dump_layout) {
        std::cout << slate::serialize_layout_json(slate::default_ds2_layout());
        return 0;
    }

    if (!bios_file.empty() && core_path.empty()) {
        const auto res = slate::validate_bios_file(bios_file);
        std::cout << "File:   " << res.file_name << "\n"
                  << "Size:   " << res.file_size_bytes << " bytes\n"
                  << "Region: " << res.region << "\n"
                  << "Ver:    " << res.version << "\n"
                  << "Date:   " << res.build_date << "\n"
                  << "SHA256: " << res.sha256 << "\n"
                  << "Status: " << res.message << "\n";
        return res.status == slate::BiosStatus::Invalid ? 1 : 0;
    }

    if (!rom_dir.empty()) {
        const auto roms = slate::scan_rom_directory(rom_dir);
        std::cout << "Found " << roms.size() << " supported ROM(s) in " << rom_dir << ":\n";
        for (const auto& r : roms) {
            std::cout << "  - " << r.title << " [" << r.extension << "] "
                      << (r.serial.empty() ? "" : "(" + r.serial + ") ")
                      << r.size_bytes << " bytes\n";
        }
        return 0;
    }

    if (core_path.empty()) {
        print_usage();
        return 0;
    }

    LibHandle handle = open_lib(core_path.c_str());
    if (!handle) {
        std::cerr << "Failed to load core module: " << core_path << "\n";
        return 1;
    }

    auto get_vt = reinterpret_cast<Ps2CoreGetVTableFn>(get_sym(handle, PS2CORE_ENTRYPOINT_SYMBOL));
    if (!get_vt) {
        std::cerr << "Core module missing symbol: " << PS2CORE_ENTRYPOINT_SYMBOL << "\n";
        close_lib(handle);
        return 1;
    }

    const Ps2CoreVTable* vt = get_vt();
    if (!vt || vt->abi_version != PS2CORE_ABI_VERSION) {
        std::cerr << "Core ABI mismatch (expected v" << PS2CORE_ABI_VERSION << ")\n";
        close_lib(handle);
        return 1;
    }

    Ps2CoreInfo info{};
    vt->get_info(&info);
    std::cout << "Loaded core: " << info.name << " (" << info.id << " v" << info.version
              << ", " << info.target_arch << ", " << info.license << ")\n";

    Ps2CoreHostCallbacks cbs{host_log, nullptr, nullptr};
    Ps2CoreContext* ctx = nullptr;
    if (vt->create(&cbs, &ctx) != PS2CORE_OK || !ctx) {
        close_lib(handle);
        return 1;
    }

    Ps2CoreConfig cfg{};
    cfg.bios_dir = bios_file.empty() ? "./bios" : bios_file.c_str();
    cfg.renderer = PS2CORE_RENDERER_VULKAN;
    cfg.resolution_scale = 1.0f;
    cfg.vsync_enabled = 1;
    cfg.frame_limit = 1;

    vt->init(ctx, &cfg);
    vt->load_game(ctx, rom_path.empty() ? "diagnostic://demo.iso" : rom_path.c_str());

    for (int i = 0; i < frames; ++i) {
        vt->run_frame(ctx);
    }

    Ps2CoreTelemetry tel{};
    vt->get_telemetry(ctx, &tel);
    std::cout << "Completed " << tel.frames_rendered << " frame(s) via driver '"
              << (tel.active_driver ? tel.active_driver : "unknown") << "'.\n";

    vt->unload_game(ctx);
    vt->destroy(ctx);
    close_lib(handle);
    return 0;
}
