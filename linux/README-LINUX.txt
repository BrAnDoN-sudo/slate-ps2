SlatePS2 v1.0.0 — Linux Release
================================

This archive contains the native Linux SDL2 + Vulkan build of SlatePS2,
sharing the same `ps2core_api` v1 ABI, `libcore_armsx2.so` adapter, Vulkan
presenter, and ring-buffered audio architecture as the Android release.

Contents
--------
- slate-ps2                 Native SDL2 + Vulkan desktop frontend & CLI
- lib/libcore_armsx2.so     SlatePS2 libretro -> ps2core_api bridge
- lib/armsx2_libretro.so    Pinned ARMSX2 emulation core (GPL-3.0)
- pcsx2/resources/          ARMSX2 runtime resource data
- slate-ps2.desktop         Optional XDG desktop shortcut
- slate-ps2.svg             DualShock 2 application icon

Runtime Requirements
--------------------
- Vulkan 1.1+ driver (`vulkan-icd-loader` + GPU driver)
- SDL2 runtime (`libsdl2-2.0-0`)
- Optional: `zenity` or `kdialog` for graphical BIOS/ROM file pickers

Quick Start
-----------
1. Extract the tarball and run:
     ./slate-ps2
   (Or launch a game directly: ./slate-ps2 /path/to/game.iso)

2. On first launch, select your own dumped PlayStation 2 BIOS. SlatePS2
   validates it and copies it automatically to:
     ${XDG_DATA_HOME:-~/.local/share}/slate-ps2/system/pcsx2/bios/

   CLI alternative:
     ./slate-ps2 --import-bios /path/to/scph10000.bin

Controls
--------
- USB / Bluetooth controllers (DualShock, DualSense, Xbox, etc.) are
  mapped automatically via SDL GameController with hotplug support.
- Keyboard fallback: Arrow keys (D-pad), Z/X/A/S (Cross/Circle/Square/Triangle),
  Q/E (L1/R1), 1/3 (L2/R2), Enter (Start), Backspace (Select).
- Hotkeys:
    F11   Toggle fullscreen
    F3    Toggle FPS counter in window title
    F5    Save state (slot 0)
    F7    Load state (slot 0)
    P     Pause / Resume
    Esc   Exit cleanly (flushes Memory Cards)

Legal Notice
------------
No copyrighted PlayStation 2 BIOS files or game ROMs are included.
Licensed under the GNU General Public License v3.0.
