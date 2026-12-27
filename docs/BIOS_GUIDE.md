# PS2 BIOS Setup Guide

SlatePS2 requires a PlayStation 2 BIOS image dumped from your **own** PS2 console.

- **Why:** The BIOS initializes the PS2 hardware, system clock, and memory cards before booting games.
- **How SlatePS2 handles it:** Tap **Setup → Select BIOS File**. Choose your extracted `.bin` dump (standard retail dumps are 4 MB). SlatePS2 automatically copies it atomically into its private `bios/` directory, verifies its `ROMDIR` table, reads the `ROMVER` region/version/build date, and computes its SHA-256 hash.
- **What will be rejected:** Compressed archives (`.zip`, `.7z`, `.rar`), game `.iso` files, and `.elf` executables.
