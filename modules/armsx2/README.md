# ARMSX2 Modular Core

`libcore_armsx2.so` is a **libretro → `ps2core_api` v1 bridge** targeting ARMSX2's `armsx2_libretro.so` shared library on **Android (`arm64-v8a`)** and **Linux (`x86_64` / `aarch64`)**.

## Pinned Upstream Versions (`upstream.lock.json`)
- **ARMSX2:** https://github.com/ARMSX2/ARMSX2 (GPL-3.0)
  - Pinned commit: `68122704675408cfb032120f91aada0998003a91`
  - Target: `pcsx2-libretro` (`armsx2_libretro.so`, Vulkan ≥ 1.1)
  - Required directories under `<system_dir>`: `pcsx2/bios` and `pcsx2/resources`
- **MaliSX2 (optional Android Arm Mali driver pack):** https://github.com/bmdhacks/malisx2
  - Pinned release: `v0.8.1` (`malisx2-0.8.1-62af14b8d4.zip`, ~4.45 MB)

## Building
- **Android (`arm64-v8a`):** `.github/workflows/ci-armsx2-android-full.yml` (and `.github/workflows/release.yml`) cross-compiles Bionic `libarmsx2_libretro.so` and bundles it directly into the signed release APK (`SlatePS2-v1.0.0-android-arm64.apk`).
- **Linux (`x86_64` / `aarch64`):** `.github/workflows/release.yml` compiles `armsx2_libretro.so` against glibc, packages it alongside `slate-ps2`, `libcore_armsx2.so`, and `pcsx2/resources/` into platform tarballs.

## Platform Backends
- **Android:** `VulkanPresenter` (`VK_KHR_android_surface`) + callback-driven `AAudio` sink + SAF `content://` VFS v3 bridge.
- **Linux:** `VulkanPresenter` (`SDL_Vulkan_CreateSurface`) + callback-driven SDL2 audio sink + POSIX VFS v3 bridge.

## Local Adapter Verification
The adapter is tested end-to-end against a mock `libretro` core inside `tests/test_armsx2_adapter.cpp`, verifying:
- `pcsx2/bios` & `pcsx2/resources` directory mapping
- Vulkan hardware-render & context negotiation interface registration
- DualShock 2 digital buttons + analog axes + trigger values
- Custom Vulkan driver metadata handoff
- Save-state serialize/unserialize round-trips to `slot_N.state`
