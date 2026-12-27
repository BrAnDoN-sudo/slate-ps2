# Custom Vulkan GPU Drivers

For lighter Android devices — especially **Google Pixel 8a (Tensor G3 / Arm Mali-G715)** — the system Vulkan driver can be a bigger bottleneck than raw CPU speed.

- **Mali GPUs (Pixel 8a Mali-G715, G57–G725):** Import a compatible **[MaliSX2](https://github.com/bmdhacks/malisx2)** `.zip` driver pack in **Setup → Custom Vulkan GPU Driver**.
- **Adreno GPUs (Snapdragon):** Import a compatible **Turnip** `.zip` pack.
- If a game renders incorrectly after switching drivers, switch back to **System Vulkan**.
