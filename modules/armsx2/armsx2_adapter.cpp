#include "ps2core/ps2core_api.h"

#include <memory>

/*
 * Phase 2 integration scaffold for ARMSX2 (https://github.com/ARMSX2/ARMSX2, GPL-3.0).
 *
 * When SLATE_BUILD_ARMSX2=ON and the pinned ARMSX2 git submodule is present under
 * modules/armsx2/upstream, this adapter will wrap ARMSX2's VMManager, Vulkan GS
 * renderer (with optional MaliSX2 / Turnip libvulkan path), AAudio/Oboe sink,
 * and DualShock 2 pad state behind ps2core_api v1.
 */
struct Ps2CoreContext {
    Ps2CoreHostCallbacks callbacks{};
};

namespace {

Ps2CoreStatus PS2CORE_CALL get_info(Ps2CoreInfo* out_info) {
    if (!out_info) return PS2CORE_ERR_INVALID_ARG;
    out_info->abi_version = PS2CORE_ABI_VERSION;
    out_info->id = "armsx2";
    out_info->name = "ARMSX2 Core (Scaffold)";
    out_info->version = "0.1.0-phase2";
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

Ps2CoreStatus PS2CORE_CALL create(const Ps2CoreHostCallbacks* cbs, Ps2CoreContext** out_ctx) {
    if (!out_ctx) return PS2CORE_ERR_INVALID_ARG;
    auto ctx = std::make_unique<Ps2CoreContext>();
    if (cbs) ctx->callbacks = *cbs;
    *out_ctx = ctx.release();
    return PS2CORE_OK;
}

void PS2CORE_CALL destroy(Ps2CoreContext* ctx) { delete ctx; }
Ps2CoreStatus PS2CORE_CALL unimpl_init(Ps2CoreContext*, const Ps2CoreConfig*) { return PS2CORE_ERR_UNSUPPORTED; }
Ps2CoreStatus PS2CORE_CALL unimpl_surface(Ps2CoreContext*, const Ps2CoreSurface*) { return PS2CORE_ERR_UNSUPPORTED; }
Ps2CoreStatus PS2CORE_CALL unimpl_load(Ps2CoreContext*, const char*) { return PS2CORE_ERR_UNSUPPORTED; }
Ps2CoreStatus PS2CORE_CALL unimpl_ctx(Ps2CoreContext*) { return PS2CORE_ERR_UNSUPPORTED; }
Ps2CoreStatus PS2CORE_CALL unimpl_i32(Ps2CoreContext*, int32_t) { return PS2CORE_ERR_UNSUPPORTED; }
Ps2CoreStatus PS2CORE_CALL unimpl_input(Ps2CoreContext*, uint32_t, const Ps2Ds2State*) { return PS2CORE_ERR_UNSUPPORTED; }
Ps2CoreStatus PS2CORE_CALL unimpl_opt(Ps2CoreContext*, const char*, const char*) { return PS2CORE_ERR_UNSUPPORTED; }
Ps2CoreStatus PS2CORE_CALL unimpl_tel(Ps2CoreContext*, Ps2CoreTelemetry*) { return PS2CORE_ERR_UNSUPPORTED; }

const Ps2CoreVTable kVTable = {
    PS2CORE_ABI_VERSION, get_info, create, destroy,
    unimpl_init, unimpl_surface, unimpl_load, unimpl_ctx,
    unimpl_i32, unimpl_ctx, unimpl_ctx, unimpl_input,
    unimpl_opt, unimpl_i32, unimpl_i32, unimpl_tel
};

} // namespace

extern "C" PS2CORE_EXPORT const Ps2CoreVTable* PS2CORE_CALL ps2core_get_vtable(void) {
    return &kVTable;
}
