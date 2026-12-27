#pragma once

#include "ps2core_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Ps2CoreContext Ps2CoreContext;

/*
 * Every modular core shared library (libcore_armsx2.so, core_pcsx2.dll,
 * libcore_stub.so) exports a single symbol: `ps2core_get_vtable`.
 *
 * Keeping one entry point guarantees clean version checking across dynamic
 * loads on both Android (dlopen) and Windows (LoadLibraryW).
 */
typedef struct Ps2CoreVTable {
    uint32_t abi_version;

    Ps2CoreStatus (PS2CORE_CALL *get_info)(Ps2CoreInfo* out_info);

    Ps2CoreStatus (PS2CORE_CALL *create)(
        const Ps2CoreHostCallbacks* callbacks,
        Ps2CoreContext** out_ctx
    );
    void (PS2CORE_CALL *destroy)(Ps2CoreContext* ctx);

    Ps2CoreStatus (PS2CORE_CALL *init)(Ps2CoreContext* ctx, const Ps2CoreConfig* config);
    Ps2CoreStatus (PS2CORE_CALL *set_surface)(Ps2CoreContext* ctx, const Ps2CoreSurface* surface);
    Ps2CoreStatus (PS2CORE_CALL *load_game)(Ps2CoreContext* ctx, const char* rom_path);
    Ps2CoreStatus (PS2CORE_CALL *unload_game)(Ps2CoreContext* ctx);

    Ps2CoreStatus (PS2CORE_CALL *set_paused)(Ps2CoreContext* ctx, int32_t paused);
    Ps2CoreStatus (PS2CORE_CALL *reset)(Ps2CoreContext* ctx);
    Ps2CoreStatus (PS2CORE_CALL *run_frame)(Ps2CoreContext* ctx);

    Ps2CoreStatus (PS2CORE_CALL *set_input)(Ps2CoreContext* ctx, uint32_t port, const Ps2Ds2State* state);
    Ps2CoreStatus (PS2CORE_CALL *set_option)(Ps2CoreContext* ctx, const char* key, const char* value);

    Ps2CoreStatus (PS2CORE_CALL *save_state)(Ps2CoreContext* ctx, int32_t slot);
    Ps2CoreStatus (PS2CORE_CALL *load_state)(Ps2CoreContext* ctx, int32_t slot);

    Ps2CoreStatus (PS2CORE_CALL *get_telemetry)(Ps2CoreContext* ctx, Ps2CoreTelemetry* out_telemetry);
} Ps2CoreVTable;

typedef const Ps2CoreVTable* (PS2CORE_CALL *Ps2CoreGetVTableFn)(void);

#define PS2CORE_ENTRYPOINT_SYMBOL "ps2core_get_vtable"

#ifdef __cplusplus
}
#endif
