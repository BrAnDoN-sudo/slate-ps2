#include "slate/config_store.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace slate {
namespace {

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

bool extract_string_field(const std::string& json, const std::string& key, std::string& out) {
    const std::string needle = "\"" + key + "\"";
    auto pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return false;
    ++pos;

    std::string val;
    while (pos < json.size()) {
        const char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            const char n = json[pos++];
            switch (n) {
                case '"':  val.push_back('"'); break;
                case '\\': val.push_back('\\'); break;
                case 'n':  val.push_back('\n'); break;
                case 'r':  val.push_back('\r'); break;
                case 't':  val.push_back('\t'); break;
                default:   val.push_back(n); break;
            }
        } else if (c == '"') {
            out = std::move(val);
            return true;
        } else {
            val.push_back(c);
        }
    }
    return false;
}

bool extract_bool_field(const std::string& json, const std::string& key, bool& out) {
    const std::string needle = "\"" + key + "\"";
    auto pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    if (json.compare(pos, 4, "true") == 0) { out = true; return true; }
    if (json.compare(pos, 5, "false") == 0) { out = false; return true; }
    return false;
}

bool extract_float_field(const std::string& json, const std::string& key, float& out) {
    const std::string needle = "\"" + key + "\"";
    auto pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    try {
        size_t consumed = 0;
        const float v = std::stof(json.substr(pos), &consumed);
        if (consumed > 0) {
            out = v;
            return true;
        }
    } catch (...) {
        return false;
    }
    return false;
}

void parse_per_game_cores(const std::string& json, std::unordered_map<std::string, std::string>& map) {
    const std::string needle = "\"per_game_cores\"";
    auto pos = json.find(needle);
    if (pos == std::string::npos) return;
    pos = json.find('{', pos + needle.size());
    if (pos == std::string::npos) return;
    auto end = json.find('}', pos + 1);
    if (end == std::string::npos) return;

    const std::string obj = json.substr(pos + 1, end - pos - 1);
    size_t i = 0;
    while (i < obj.size()) {
        auto k1 = obj.find('"', i);
        if (k1 == std::string::npos) break;
        auto k2 = obj.find('"', k1 + 1);
        if (k2 == std::string::npos) break;
        auto colon = obj.find(':', k2 + 1);
        if (colon == std::string::npos) break;
        auto v1 = obj.find('"', colon + 1);
        if (v1 == std::string::npos) break;
        auto v2 = obj.find('"', v1 + 1);
        if (v2 == std::string::npos) break;
        map[obj.substr(k1 + 1, k2 - k1 - 1)] = obj.substr(v1 + 1, v2 - v1 - 1);
        i = v2 + 1;
    }
}

} // namespace

std::string serialize_config_json(const SlateConfig& cfg) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);
    oss << "{\n";
    oss << "  \"preferred_core\": \"" << json_escape(cfg.preferred_core) << "\",\n";
    oss << "  \"renderer\": \"" << json_escape(cfg.renderer) << "\",\n";
    oss << "  \"custom_vulkan_driver\": \"" << json_escape(cfg.custom_vulkan_driver) << "\",\n";
    oss << "  \"resolution_scale\": " << cfg.resolution_scale << ",\n";
    oss << "  \"vsync_enabled\": " << (cfg.vsync_enabled ? "true" : "false") << ",\n";
    oss << "  \"frame_limit\": " << (cfg.frame_limit ? "true" : "false") << ",\n";
    oss << "  \"widescreen_patch\": " << (cfg.widescreen_patch ? "true" : "false") << ",\n";
    oss << "  \"auto_hide_touch_controls\": " << (cfg.auto_hide_touch_controls ? "true" : "false") << ",\n";
    oss << "  \"haptics_enabled\": " << (cfg.haptics_enabled ? "true" : "false") << ",\n";
    oss << "  \"active_layout_profile\": \"" << json_escape(cfg.active_layout_profile) << "\",\n";
    oss << "  \"per_game_cores\": {";
    bool first = true;
    for (const auto& [serial, core] : cfg.per_game_cores) {
        if (!first) oss << ",";
        first = false;
        oss << "\n    \"" << json_escape(serial) << "\": \"" << json_escape(core) << "\"";
    }
    if (!cfg.per_game_cores.empty()) oss << "\n  ";
    oss << "}\n";
    oss << "}\n";
    return oss.str();
}

bool deserialize_config_json(const std::string& json, SlateConfig& out_cfg) {
    if (json.find('{') == std::string::npos || json.find('}') == std::string::npos) {
        return false;
    }
    SlateConfig cfg = out_cfg;
    extract_string_field(json, "preferred_core", cfg.preferred_core);
    extract_string_field(json, "renderer", cfg.renderer);
    extract_string_field(json, "custom_vulkan_driver", cfg.custom_vulkan_driver);
    extract_float_field(json, "resolution_scale", cfg.resolution_scale);
    cfg.resolution_scale = std::clamp(cfg.resolution_scale, 0.5f, 4.0f);
    extract_bool_field(json, "vsync_enabled", cfg.vsync_enabled);
    extract_bool_field(json, "frame_limit", cfg.frame_limit);
    extract_bool_field(json, "widescreen_patch", cfg.widescreen_patch);
    extract_bool_field(json, "auto_hide_touch_controls", cfg.auto_hide_touch_controls);
    extract_bool_field(json, "haptics_enabled", cfg.haptics_enabled);
    extract_string_field(json, "active_layout_profile", cfg.active_layout_profile);
    cfg.per_game_cores.clear();
    parse_per_game_cores(json, cfg.per_game_cores);
    out_cfg = std::move(cfg);
    return true;
}

} // namespace slate
