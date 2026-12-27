# Architecture

## Separate Binaries, Single Repository
Android and Windows produce **separate native binaries** (`.apk` for Android ARM64; `.exe`/`.zip` for Windows x86-64/ARM64), while sharing:

- `core-api/` — one versioned C ABI (`ps2core_api.h`)
- `core-common/` — shared C++20 BIOS validator, ROM scanner, config JSON, DualShock 2 layout schema
- `docs/` — unified specs and legal setup guides

## Keeping the Android APK Light
- Android compiles **exclusively for `arm64-v8a`** (no `armeabi-v7a`, `x86`, `x86_64`, or PCSX2 desktop code).
- ARMSX2 (`libcore_armsx2.so`) is built as an **independent modular core module** loaded dynamically via `dlopen` (`ps2core_get_vtable`).
- Custom Vulkan GPU driver packs (**MaliSX2**, **Turnip**) are imported or downloaded as external `.zip` archives so unused GPU drivers never inflate the APK.
