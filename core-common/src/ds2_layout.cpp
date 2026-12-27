#include "slate/ds2_layout.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace slate {
namespace {

std::string json_escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

bool extract_string(const std::string& obj, const std::string& key, std::string& out) {
    const std::string needle = "\"" + key + "\"";
    auto p = obj.find(needle);
    if (p == std::string::npos) return false;
    p = obj.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    p = obj.find('"', p + 1);
    if (p == std::string::npos) return false;
    auto e = obj.find('"', p + 1);
    if (e == std::string::npos) return false;
    out = obj.substr(p + 1, e - p - 1);
    return true;
}

bool extract_float(const std::string& obj, const std::string& key, float& out) {
    const std::string needle = "\"" + key + "\"";
    auto p = obj.find(needle);
    if (p == std::string::npos) return false;
    p = obj.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) ++p;
    try {
        size_t consumed = 0;
        float v = std::stof(obj.substr(p), &consumed);
        if (consumed > 0) { out = v; return true; }
    } catch (...) {}
    return false;
}

bool extract_bool(const std::string& obj, const std::string& key, bool& out) {
    const std::string needle = "\"" + key + "\"";
    auto p = obj.find(needle);
    if (p == std::string::npos) return false;
    p = obj.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) ++p;
    if (obj.compare(p, 4, "true") == 0) { out = true; return true; }
    if (obj.compare(p, 5, "false") == 0) { out = false; return true; }
    return false;
}

} // namespace

Ds2LayoutProfile default_ds2_layout() {
    Ds2LayoutProfile p;
    p.name = "Default";
    p.controls = {
        {"dpad",        0.13f, 0.56f, 1.0f, 0.65f, true},
        {"left_stick",  0.22f, 0.80f, 1.0f, 0.60f, true},
        {"face",        0.87f, 0.56f, 1.0f, 0.65f, true},
        {"right_stick", 0.78f, 0.80f, 1.0f, 0.58f, true},
        {"l1",          0.11f, 0.27f, 1.0f, 0.62f, true},
        {"l2",          0.11f, 0.14f, 1.0f, 0.62f, true},
        {"r1",          0.89f, 0.27f, 1.0f, 0.62f, true},
        {"r2",          0.89f, 0.14f, 1.0f, 0.62f, true},
        {"l3",          0.32f, 0.86f, 0.85f, 0.50f, false},
        {"r3",          0.68f, 0.86f, 0.85f, 0.50f, false},
        {"select",      0.43f, 0.90f, 0.90f, 0.60f, true},
        {"start",       0.57f, 0.90f, 0.90f, 0.60f, true}
    };
    return p;
}

std::string serialize_layout_json(const Ds2LayoutProfile& profile) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(3);
    oss << "{\n";
    oss << "  \"name\": \"" << json_escape(profile.name) << "\",\n";
    oss << "  \"snap_to_grid\": " << (profile.snap_to_grid ? "true" : "false") << ",\n";
    oss << "  \"stick_deadzone\": " << profile.stick_deadzone << ",\n";
    oss << "  \"stick_sensitivity\": " << profile.stick_sensitivity << ",\n";
    oss << "  \"controls\": [\n";
    for (size_t i = 0; i < profile.controls.size(); ++i) {
        const auto& c = profile.controls[i];
        oss << "    {"
            << "\"id\": \"" << json_escape(c.id) << "\", "
            << "\"x\": " << c.x << ", "
            << "\"y\": " << c.y << ", "
            << "\"scale\": " << c.scale << ", "
            << "\"opacity\": " << c.opacity << ", "
            << "\"visible\": " << (c.visible ? "true" : "false")
            << "}" << (i + 1 < profile.controls.size() ? "," : "") << "\n";
    }
    oss << "  ]\n";
    oss << "}\n";
    return oss.str();
}

bool deserialize_layout_json(const std::string& json, Ds2LayoutProfile& out_profile) {
    if (json.find('{') == std::string::npos) return false;
    Ds2LayoutProfile p = default_ds2_layout();
    extract_string(json, "name", p.name);
    extract_bool(json, "snap_to_grid", p.snap_to_grid);
    extract_float(json, "stick_deadzone", p.stick_deadzone);
    extract_float(json, "stick_sensitivity", p.stick_sensitivity);
    p.stick_deadzone = std::clamp(p.stick_deadzone, 0.0f, 0.45f);
    p.stick_sensitivity = std::clamp(p.stick_sensitivity, 0.25f, 2.5f);

    auto arr_start = json.find("\"controls\"");
    if (arr_start != std::string::npos) {
        arr_start = json.find('[', arr_start);
        auto arr_end = (arr_start != std::string::npos) ? json.find(']', arr_start) : std::string::npos;
        if (arr_start != std::string::npos && arr_end != std::string::npos) {
            std::vector<Ds2ControlPlacement> parsed;
            size_t pos = arr_start + 1;
            while (pos < arr_end) {
                auto o1 = json.find('{', pos);
                if (o1 == std::string::npos || o1 >= arr_end) break;
                auto o2 = json.find('}', o1 + 1);
                if (o2 == std::string::npos || o2 > arr_end) break;
                std::string obj = json.substr(o1, o2 - o1 + 1);
                Ds2ControlPlacement c;
                if (extract_string(obj, "id", c.id)) {
                    extract_float(obj, "x", c.x);
                    extract_float(obj, "y", c.y);
                    extract_float(obj, "scale", c.scale);
                    extract_float(obj, "opacity", c.opacity);
                    extract_bool(obj, "visible", c.visible);
                    c.x = std::clamp(c.x, 0.02f, 0.98f);
                    c.y = std::clamp(c.y, 0.02f, 0.98f);
                    c.scale = std::clamp(c.scale, 0.5f, 2.0f);
                    c.opacity = std::clamp(c.opacity, 0.1f, 1.0f);
                    parsed.push_back(std::move(c));
                }
                pos = o2 + 1;
            }
            if (!parsed.empty()) {
                p.controls = std::move(parsed);
            }
        }
    }

    out_profile = std::move(p);
    return true;
}

} // namespace slate
