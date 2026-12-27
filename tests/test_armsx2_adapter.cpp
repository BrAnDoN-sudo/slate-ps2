#include "ps2core/ps2core_api.h"
#include "slate/driver_pack.hpp"

#include <filesystem>
#include <string>

#if defined(_WIN32)
    #include <windows.h>
#else
    #include <dlfcn.h>
#endif

void register_test(const char* name, void (*fn)());
void test_fail(const char* expr, const char* file, int line);

#define EXPECT_TRUE(x) do { if (!(x)) test_fail(#x, __FILE__, __LINE__); } while (0)
#define EXPECT_EQ(a, b) do { if ((a) != (b)) test_fail(#a " == " #b, __FILE__, __LINE__); } while (0)

namespace {

void test_driver_pack_meta_parser() {
    const std::string meta = R"json({
      "schemaVersion": 1,
      "name": "MaliSX2 v0.8.1",
      "description": "Vulkan driver for Arm Mali v7/v9/v11 (incl. Mali-G715)",
      "author": "bmdhacks",
      "packageVersion": "v0.8.1",
      "driverVersion": "0.8.1",
      "minApi": 29,
      "libraryName": "libvulkan_malisx2.so"
    })json";
    auto m = slate::parse_driver_pack_meta_json(meta);
    EXPECT_TRUE(m.valid);
    EXPECT_EQ(m.name, "MaliSX2 v0.8.1");
    EXPECT_EQ(m.library_name, "libvulkan_malisx2.so");
    EXPECT_EQ(m.min_api, 29);

    auto bad = slate::parse_driver_pack_meta_json("{\"author\":\"only\"}");
    EXPECT_TRUE(!bad.valid);
}

void test_armsx2_adapter_with_mock_libretro() {
#if defined(SLATE_ARMSX2_ADAPTER_PATH) && defined(SLATE_MOCK_LIBRETRO_PATH)
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / "slate_armsx2_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    const fs::path bios_dir = tmp / "pcsx2" / "bios";
    const fs::path savestate_dir = tmp / "savestates";
    fs::create_directories(bios_dir, ec);

    #if defined(_WIN32)
        HMODULE h = LoadLibraryA(SLATE_ARMSX2_ADAPTER_PATH);
        EXPECT_TRUE(h != nullptr);
        auto get_vt = reinterpret_cast<Ps2CoreGetVTableFn>(GetProcAddress(h, PS2CORE_ENTRYPOINT_SYMBOL));
    #else
        void* h = dlopen(SLATE_ARMSX2_ADAPTER_PATH, RTLD_NOW);
        EXPECT_TRUE(h != nullptr);
        auto get_vt = reinterpret_cast<Ps2CoreGetVTableFn>(dlsym(h, PS2CORE_ENTRYPOINT_SYMBOL));
    #endif
    EXPECT_TRUE(get_vt != nullptr);
    const Ps2CoreVTable* vt = get_vt();
    EXPECT_TRUE(vt != nullptr);
    EXPECT_EQ(vt->abi_version, PS2CORE_ABI_VERSION);

    Ps2CoreInfo info{};
    EXPECT_EQ(vt->get_info(&info), PS2CORE_OK);
    EXPECT_EQ(std::string(info.id), "armsx2");
    EXPECT_EQ(std::string(info.target_arch), "arm64-v8a");

    Ps2CoreContext* ctx = nullptr;
    EXPECT_EQ(vt->create(nullptr, &ctx), PS2CORE_OK);
    EXPECT_EQ(vt->set_option(ctx, "libretro_core_path", SLATE_MOCK_LIBRETRO_PATH), PS2CORE_OK);

    Ps2CoreConfig cfg{};
    const std::string bios_str = bios_dir.string();
    const std::string ss_str = savestate_dir.string();
    cfg.bios_dir = bios_str.c_str();
    cfg.savestate_dir = ss_str.c_str();
    cfg.custom_vulkan_driver_path = "malisx2-0.8.1-62af14b8d4.zip";
    cfg.resolution_scale = 2.0f;
    EXPECT_EQ(vt->init(ctx, &cfg), PS2CORE_OK);

    // Adapter must ensure <system>/pcsx2/resources exists for ARMSX2.
    EXPECT_TRUE(fs::exists(tmp / "pcsx2" / "resources"));

    EXPECT_EQ(vt->load_game(ctx, "/tmp/fake_game.iso"), PS2CORE_OK);

    Ps2Ds2State ds2{};
    ds2.buttons = PS2_BTN_CROSS;
    ds2.left_x = 0.9f;
    ds2.l2_analog = 200;
    EXPECT_EQ(vt->set_input(ctx, 0, &ds2), PS2CORE_OK);
    EXPECT_EQ(vt->run_frame(ctx), PS2CORE_OK);

    EXPECT_EQ(vt->save_state(ctx, 0), PS2CORE_OK);
    EXPECT_TRUE(fs::exists(savestate_dir / "slot_0.state"));
    EXPECT_EQ(vt->load_state(ctx, 0), PS2CORE_OK);

    Ps2CoreTelemetry tel{};
    EXPECT_EQ(vt->get_telemetry(ctx, &tel), PS2CORE_OK);
    EXPECT_EQ(tel.frames_rendered, uint64_t{1});
    EXPECT_EQ(std::string(tel.active_driver), "malisx2-0.8.1-62af14b8d4.zip");

    EXPECT_EQ(vt->unload_game(ctx), PS2CORE_OK);
    vt->destroy(ctx);

    #if defined(_WIN32)
        FreeLibrary(h);
    #else
        dlclose(h);
    #endif
    fs::remove_all(tmp, ec);
#endif
}

struct Registrar {
    Registrar() {
        register_test("driver_pack_meta_json_parser", test_driver_pack_meta_parser);
        register_test("armsx2_adapter_libretro_bridge", test_armsx2_adapter_with_mock_libretro);
    }
} s_reg;

} // namespace
