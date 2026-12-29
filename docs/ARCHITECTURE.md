# Architecture

## Separate Binaries, Single Repository
Android and Linux produce **separate native binaries** (a signed `.apk` for Android ARM64; `.tar.gz` bundles for Linux `x86-64` and `arm64`), while sharing:

- `core-api/` — one versioned C ABI (`ps2core_api.h`)
- `core-common/` — shared C++20 BIOS validator, ROM scanner, config JSON, DualShock 2 layout schema
- `modules/armsx2/` — shared `libretro → ps2core_api` v1 bridge, Vulkan presenter, and ring-buffered audio sink
- `docs/` — unified specs and legal setup guides

Desktop Linux runs a native **SDL2 + Vulkan** frontend (`slate-ps2`) rather than executing the Android APK directly, sharing the exact same `libcore_armsx2.so` bridge and `armsx2_libretro.so` core architecture.

## Keeping Builds Light
- Android compiles **exclusively for `arm64-v8a`** (no `armeabi-v7a`, `x86`, or `x86_64`).
- ARMSX2 (`libcore_armsx2.so`) is built as an **independent modular core module** loaded dynamically via `dlopen` (`ps2core_get_vtable`).
- Optional custom Vulkan GPU driver packs (**MaliSX2**, **Turnip**) are imported or downloaded as external `.zip` archives so unused GPU drivers never inflate the APK.
