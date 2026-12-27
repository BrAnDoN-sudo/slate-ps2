# ARMSX2 Modular Core (Phase 2)

`libcore_armsx2.so` is a real **libretro → `ps2core_api` v1 bridge** targeting ARMSX2's official `armsx2_libretro.so` shared library (`arm64-v8a`).

## Pinned Upstream Versions (`upstream.lock.json`)
- **ARMSX2:** https://github.com/ARMSX2/ARMSX2 (GPL-3.0)
  - Pinned commit: `68122704675408cfb032120f91aada0998003a91`
  - Target: `pcsx2-libretro` (`armsx2_libretro.so`, Vulkan ≥ 1.1)
  - Required directories under `<system_dir>`: `pcsx2/bios` and `pcsx2/resources`
- **MaliSX2 (Pixel 8a / Mali-G715):** https://github.com/bmdhacks/malisx2
  - Pinned release: `v0.8.1` (`malisx2-0.8.1-62af14b8d4.zip`, ~4.45 MB)

## Building the Real Upstream Core Module
Trigger the **`ARMSX2 Module (ARM64)`** GitHub Actions workflow (`.github/workflows/ci-armsx2-module.yml`) via **Actions → Run workflow** to build `armsx2_libretro.so` + `resources/` + SHA-256 checksums on `ubuntu-22.04-arm`.

## Local Adapter Verification
The adapter itself compiles and is tested end-to-end against a mock `libretro` core inside `tests/test_armsx2_adapter.cpp`, verifying:
- `pcsx2/bios` & `pcsx2/resources` directory mapping
- DualShock 2 digital buttons + analog axes + trigger values
- Custom Vulkan driver metadata handoff
- Save-state serialize/unserialize round-trips to `slot_N.state`
