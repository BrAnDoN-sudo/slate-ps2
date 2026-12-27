#pragma once

#include <string>
#include <unordered_map>

namespace slate {

struct SlateConfig {
    std::string preferred_core = "armsx2";      // "armsx2", "pcsx2", "stub"
    std::string renderer = "vulkan";            // "auto", "vulkan", "gles", "software"
    std::string custom_vulkan_driver;           // Optional MaliSX2 / Turnip pack path
    float resolution_scale = 1.0f;              // 1.0..4.0
    bool vsync_enabled = true;
    bool frame_limit = true;
    bool widescreen_patch = false;
    bool auto_hide_touch_controls = true;
    bool haptics_enabled = true;
    std::string active_layout_profile = "Default";
    std::unordered_map<std::string, std::string> per_game_cores;
};

std::string serialize_config_json(const SlateConfig& cfg);
bool deserialize_config_json(const std::string& json, SlateConfig& out_cfg);

} // namespace slate
