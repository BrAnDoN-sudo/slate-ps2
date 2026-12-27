# PCSX2 Modular Core (Phase 3)

Target output: `core_pcsx2.dll` (`x86_64` on Windows). Never bundled into Android APKs.

- **Upstream:** https://github.com/PCSX2/pcsx2 (GPL-3.0)

## Integration Steps (Phase 3)
1. Add pinned submodule: `git submodule add https://github.com/PCSX2/pcsx2.git modules/pcsx2/upstream`
2. Configure MSVC + vcpkg dependencies in `.github/workflows/ci-windows.yml` with `-DSLATE_BUILD_PCSX2=ON`.
3. Implement `ps2core_api` v1 lifecycle & `HWND` Vulkan surface handoff in `pcsx2_adapter.cpp`.
4. Ship portable Windows ZIP containing `slate_host.exe` + `core_pcsx2.dll`.
