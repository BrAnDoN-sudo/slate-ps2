# SlatePS2

A sleek, minimalist PlayStation 2 emulator frontend built for **Android (ARM64)** and **Linux (`x86-64` / `arm64`)**, powered by a modular **[ARMSX2](https://github.com/ARMSX2/ARMSX2)** core.

> **Legal notice:** SlatePS2 does **not** include, link to, or download any copyrighted PlayStation 2 BIOS files or game ROMs. You must dump your own BIOS and games from hardware and discs you own.

---

## Releases (`v1.0.0`)

Download ready-to-run builds from **[GitHub Releases](https://github.com/BrAnDoN-sudo/slate-ps2/releases)**:

| Platform | Artifact | Notes |
| --- | --- | --- |
| **Android (`arm64-v8a`)** | `SlatePS2-v1.0.0-android-arm64.apk` | Signed release APK with bundled `libarmsx2_libretro.so`, 16 KB page-aligned |
| **Linux (`x86-64`)** | `SlatePS2-v1.0.0-linux-x86_64.tar.gz` | Native SDL2 + Vulkan frontend bundled with `libcore_armsx2.so` & `armsx2_libretro.so` |
| **Linux (`arm64`)** | `SlatePS2-v1.0.0-linux-arm64.tar.gz` | Native SDL2 + Vulkan frontend bundled with `libcore_armsx2.so` & `armsx2_libretro.so` |
| **Checksums** | `SHA256SUMS.txt` | SHA-256 verification hashes for all release assets |

> **Note on Linux builds:** Desktop Linux ships a native **SDL2 + Vulkan** frontend (`slate-ps2`) compiled from this repository and sharing the same `ps2core_api` v1 ABI, `libcore_armsx2.so` adapter, Vulkan presenter, and ring-buffered audio sink—rather than executing an Android APK directly.

---

## Highlights

- **Guided PS2 BIOS setup:** Built-in ROMDIR validator + SHA-256 verification with one-tap file picking that copies your BIOS into `pcsx2/bios/` automatically (ignoring `.mec`/`.nvm` sidecar files).
- **Modular ARMSX2 core bundled out of the box:** No extra core downloads required after install. Optional custom `.so` cores and external Vulkan GPU driver packs (**[MaliSX2](https://github.com/bmdhacks/malisx2)**, **Turnip**) remain supported on Android.
- **Sleek minimalist UI & DualShock 2 controls:** Onscreen DualShock 2 overlay with full Edit Mode, show/hide toggle, FPS counter toggle, and automatic Bluetooth/USB controller mapping (Android & Linux).
- **Vulkan rendering & low-latency audio:** Centered 4:3 (or 16:9 widescreen) swapchain blit, callback-driven `AAudio` sink on Android and SDL2 audio sink on Linux, and clean exit teardown that flushes Memory Cards properly.
- **Android-only ARM64 focus:** Android builds compile exclusively for `arm64-v8a` with no legacy 32-bit or x86 slices.

---

## Repository Layout

| Path | Description |
| --- | --- |
| `core-api/` | Thin versioned C ABI (`ps2core_api.h`) decoupling UIs from emulator cores |
| `core-common/` | Shared C++20 code: PS2 BIOS ROMDIR validator + SHA-256, ROM scanner, config & DS2 layout JSON |
| `modules/armsx2/` | Shared `libretro → ps2core_api` v1 bridge (`libcore_armsx2.so`), Vulkan presenter, and audio sink |
| `modules/stub/` | Diagnostic core implementing `ps2core_api` v1 for CI and automated testing |
| `android/` | Kotlin + Jetpack Compose minimalist app, SAF VFS v3 bridge, DS2 overlay editor, Bluetooth controller mapper |
| `linux/` | Native C++20 SDL2 + Vulkan desktop frontend, CLI tools, `.desktop` entry, and SVG icon |
| `tests/` | Zero-dependency C++20 unit tests covering ABI, BIOS validation, ROM scanning, and config/layout JSON |
| `docs/` | Architecture, legal BIOS dumping guide, and custom Vulkan GPU driver notes |

---

## Building from Source (Linux Core, Desktop Frontend & Tests)

Prerequisites on Debian/Ubuntu:

```bash
sudo apt-get install -y cmake ninja-build pkg-config libsdl2-dev libvulkan-dev
```

Configure, build, and test:

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Run the desktop frontend (GUI launches automatically when no CLI action flag is passed):

```bash
./build/linux/slate-ps2
./build/linux/slate-ps2 --help
./build/linux/slate-ps2 --headless --core ./build/modules/stub/libcore_stub.so --frames 5
```

---

## License

Licensed under the **GNU General Public License v3.0** (`LICENSE`).
