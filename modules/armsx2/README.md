# ARMSX2 Modular Core (Phase 2)

Target output: `libcore_armsx2.so` (`arm64-v8a` on Android; optional `core_armsx2.dll` on Windows ARM64).

- **Upstream:** https://github.com/ARMSX2/ARMSX2 (GPL-3.0)
- **Custom Mali GPU driver:** https://github.com/bmdhacks/malisx2 (targets Mali-G715 on Pixel 8a / Tensor G3 plus older/newer Mali GPUs)

## Integration Steps (Phase 2)
1. Add pinned submodule: `git submodule add https://github.com/ARMSX2/ARMSX2.git modules/armsx2/upstream`
2. Build core library target with Android NDK (`arm64-v8a`, `-DSLATE_BUILD_ARMSX2=ON`)
3. Implement `init` / `set_surface` / `load_game` / `run_frame` / `set_input` in `armsx2_adapter.cpp`, forwarding `custom_vulkan_driver_path` when the user selects a MaliSX2 or Turnip `.zip` pack.
4. Package `libcore_armsx2.so` + SHA-256 manifest as a separate GitHub Releases asset so the base Android APK stays lean.
