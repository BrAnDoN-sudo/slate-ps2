#include "ps2core/ps2core_api.h"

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

struct CallbackState {
    int log_count = 0;
    int rumble_count = 0;
};

void PS2CORE_CALL on_log(Ps2CoreLogLevel, const char*, void* ud) {
    static_cast<CallbackState*>(ud)->log_count++;
}

void PS2CORE_CALL on_rumble(float, float, void* ud) {
    static_cast<CallbackState*>(ud)->rumble_count++;
}

void test_stub_core_dynamic_load_and_lifecycle() {
#ifdef SLATE_STUB_CORE_PATH
    #if defined(_WIN32)
        HMODULE handle = LoadLibraryA(SLATE_STUB_CORE_PATH);
        EXPECT_TRUE(handle != nullptr);
        auto get_vt = reinterpret_cast<Ps2CoreGetVTableFn>(
            GetProcAddress(handle, PS2CORE_ENTRYPOINT_SYMBOL)
        );
    #else
        void* handle = dlopen(SLATE_STUB_CORE_PATH, RTLD_NOW);
        EXPECT_TRUE(handle != nullptr);
        auto get_vt = reinterpret_cast<Ps2CoreGetVTableFn>(
            dlsym(handle, PS2CORE_ENTRYPOINT_SYMBOL)
        );
    #endif
    EXPECT_TRUE(get_vt != nullptr);
    const Ps2CoreVTable* vt = get_vt();
    EXPECT_TRUE(vt != nullptr);
    EXPECT_EQ(vt->abi_version, PS2CORE_ABI_VERSION);

    Ps2CoreInfo info{};
    EXPECT_EQ(vt->get_info(&info), PS2CORE_OK);
    EXPECT_EQ(std::string(info.id), "stub");
    EXPECT_EQ(std::string(info.license), "GPL-3.0");

    CallbackState cb_state;
    Ps2CoreHostCallbacks cbs{on_log, on_rumble, &cb_state};
    Ps2CoreContext* ctx = nullptr;
    EXPECT_EQ(vt->create(&cbs, &ctx), PS2CORE_OK);
    EXPECT_TRUE(ctx != nullptr);

    Ps2CoreConfig cfg{};
    cfg.bios_dir = "/tmp/bios";
    cfg.renderer = PS2CORE_RENDERER_VULKAN;
    cfg.resolution_scale = 1.0f;
    cfg.custom_vulkan_driver_path = "MaliSX2";
    EXPECT_EQ(vt->init(ctx, &cfg), PS2CORE_OK);
    EXPECT_EQ(vt->load_game(ctx, "/tmp/demo.iso"), PS2CORE_OK);

    Ps2Ds2State input{};
    input.buttons = PS2_BTN_CROSS;
    input.left_x = 0.5f;
    EXPECT_EQ(vt->set_input(ctx, 0, &input), PS2CORE_OK);
    EXPECT_EQ(vt->run_frame(ctx), PS2CORE_OK);
    EXPECT_EQ(vt->run_frame(ctx), PS2CORE_OK);

    Ps2CoreTelemetry tel{};
    EXPECT_EQ(vt->get_telemetry(ctx, &tel), PS2CORE_OK);
    EXPECT_EQ(tel.frames_rendered, uint64_t{2});
    EXPECT_EQ(std::string(tel.active_driver), "MaliSX2");
    EXPECT_TRUE(cb_state.log_count > 0);
    EXPECT_TRUE(cb_state.rumble_count == 2);

    EXPECT_EQ(vt->save_state(ctx, 0), PS2CORE_OK);
    EXPECT_EQ(vt->unload_game(ctx), PS2CORE_OK);
    vt->destroy(ctx);

    #if defined(_WIN32)
        FreeLibrary(handle);
    #else
        dlclose(handle);
    #endif
#else
    EXPECT_TRUE(false);
#endif
}

struct Registrar {
    Registrar() {
        register_test("stub_core_dlopen_lifecycle", test_stub_core_dynamic_load_and_lifecycle);
    }
} s_reg;

} // namespace
