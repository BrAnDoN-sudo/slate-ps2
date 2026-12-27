# SlatePS2

A sleek, minimalist cross-platform PlayStation 2 emulator frontend built for **Android (ARM64)** and **Windows (x86-64 / ARM64)** with a **modular core architecture** targeting **[ARMSX2](https://github.com/ARMSX2/ARMSX2)** and **[PCSX2](https://github.com/PCSX2/pcsx2)**.

> **Legal notice:** SlatePS2 does **not** include, link to, or download any copyrighted PlayStation 2 BIOS files or game ROMs. You must dump your own BIOS and games from hardware and discs you own.

---

## Why Modular Core Bundling?

Android and Windows ship as **separate platform builds** (`.apk` for Android ARM64; `.exe`/`.zip` for Windows), while sharing the exact same C ABI, C++ utility library, config/layout JSON schemas, and design language from this single repository.

- **Android (`arm64-v8a` only):** Never bundles PCSX2 desktop code, `armeabi-v7a`, or `x86` slices. Keeps the base APK lightweight and loads `libcore_armsx2.so` as a modular core library.
- **Custom GPU drivers (optional packs):** Pixel 8a (**Mali-G715** / Tensor G3) and Adreno users can import or fetch external Vulkan driver packs such as **[MaliSX2](https://github.com/bmdhacks/malisx2)** or **Turnip** without bloating the base APK.
- **Windows:** Ships only `core_pcsx2.dll` (x86-64) or `core_armsx2.dll` (ARM64).

---

## Repository Layout

| Path | Description |
| --- | --- |
| `core-api/` | Thin versioned C ABI (`ps2core_api.h`) decoupling UIs from emulator cores |
| `core-common/` | Shared C++20 code: PS2 BIOS ROMDIR validator + SHA-256, ROM scanner, config & DS2 layout JSON |
| `modules/stub/` | Working diagnostic core implementing `ps2core_api` v1 (input/surface/BIOS pipeline test) |
| `modules/armsx2/` | Phase 2 modular adapter scaffold for ARMSX2 (`libcore_armsx2.so`) |
| `modules/pcsx2/` | Phase 3 modular adapter scaffold for PCSX2 (`core_pcsx2.dll`) |
| `android/` | Kotlin + Jetpack Compose minimalist app, SAF ROM/BIOS pickers, DS2 overlay editor, JNI ABI loader |
| `windows/` | Lightweight C++20 Windows host launcher & core runner |
| `tests/` | Zero-dependency C++20 unit tests covering ABI, BIOS validation, ROM scanning, and config/layout JSON |
| `docs/` | Architecture, legal BIOS dumping guide, and MaliSX2/Turnip driver notes |

---

## Current Status — Phase 1 Complete (Foundation & Frontend MVP)

- [x] GPL-3.0 monorepo layout & CI workflows
- [x] Versioned C core ABI (`ps2core_api.h` v1)
- [x] Shared C++20 library (`core-common`) with PS2 BIOS ROMDIR parser, SHA-256, ROM metadata parser, config & DS2 layout JSON
- [x] Runnable `core_stub` diagnostic module & automated unit tests
- [x] Android Jetpack Compose frontend: minimalist dark UI, guided BIOS importer (auto-copy + validate), ROM library, modular core/driver manager, customizable DualShock 2 onscreen overlay with live Edit Mode
- [x] Windows C++20 host shell + CMake build
- [x] **Phase 2 (Bridge & CI):** Pinned ARMSX2 commit (`6812270`), real `libretro → ps2core_api` v1 bridge (`libcore_armsx2.so`) verified against mock libretro core, `pcsx2/bios` + `pcsx2/resources` layout alignment, 16 KB ELF page-size alignment, MaliSX2 `v0.8.1` driver pack manifest parser, and Linux ARM64 CI workflow (`ci-armsx2-module.yml`)
- [x] **Phase 2c (Bundled ARMSX2 & Core Switcher):** Settings **Emulation Core** selector (persisted via `SharedPreferences`) supporting bundled ARMSX2 (default), Diagnostic Core, or user-imported `.so` cores; auto-extraction of `assets/pcsx2/resources/`; `minSdk = 28`; and `ci-armsx2-android-full.yml` cross-compiling Android Bionic `libarmsx2_libretro.so` directly into the Full APK
- [x] **Phase 2d (Vulkan Presenter & AAudio):** Implemented `VulkanPresenter` (`vk_presenter.cpp`: dynamic `libvulkan.so` loader, shared `VkDevice` negotiation, `retro_hw_render_interface_vulkan` v5 callbacks, `VkSwapchainKHR` blit), low-latency Android `AAudio` sink (`audio_sink_android.cpp`), `SurfaceView`-first boot ordering, SAF-to-POSIX ROM path helper, and exact `libretro_vulkan.h` ABI constants
- [ ] **Phase 2e:** Verify live PS2 BIOS/ROM frame rendering & audio on Pixel 8a (and add `retro_vfs_interface` fallback for restricted SAF URIs if needed)
- [ ] **Phase 3:** Pin PCSX2 submodule, compile `core_pcsx2.dll` (`x86-64`), ship Windows portable release
- [ ] **Phase 4:** On-device Pixel 8a tuning (MaliSX2 vs system Vulkan driver, thermals, touch latency) + DualShock 2-inspired launcher icon refresh

---

## Quick Build (Core + Tests + Windows Host)

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

To run the host shell against the diagnostic stub core:

```bash
./build/windows/slate_host --core ./build/modules/stub/libcore_stub.so --frames 5
```

## License

Licensed under the **GNU General Public License v3.0** (`LICENSE`).
