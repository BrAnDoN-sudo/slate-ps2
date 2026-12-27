#pragma once

#include <string>
#include <vector>

namespace slate {

struct Ds2ControlPlacement {
    std::string id;        // e.g. "dpad", "face", "left_stick", "right_stick", "l1", "l2", "r1", "r2", "l3", "r3", "select", "start"
    float x = 0.5f;        // Normalized screen center X [0..1]
    float y = 0.5f;        // Normalized screen center Y [0..1]
    float scale = 1.0f;    // Scale multiplier [0.5..2.0]
    float opacity = 0.65f; // Opacity [0.1..1.0]
    bool visible = true;
};

struct Ds2LayoutProfile {
    std::string name = "Default";
    bool snap_to_grid = false;
    float stick_deadzone = 0.12f;
    float stick_sensitivity = 1.0f;
    std::vector<Ds2ControlPlacement> controls;
};

Ds2LayoutProfile default_ds2_layout();
std::string serialize_layout_json(const Ds2LayoutProfile& profile);
bool deserialize_layout_json(const std::string& json, Ds2LayoutProfile& out_profile);

} // namespace slate
