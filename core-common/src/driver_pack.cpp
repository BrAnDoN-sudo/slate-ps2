#include "slate/driver_pack.hpp"

#include <cctype>

namespace slate {
namespace {

bool extract_str(const std::string& json, const std::string& key, std::string& out) {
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
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            val.push_back(json[pos++]);
        } else if (c == '"') {
            out = std::move(val);
            return true;
        } else {
            val.push_back(c);
        }
    }
    return false;
}

bool extract_int(const std::string& json, const std::string& key, int& out) {
    const std::string needle = "\"" + key + "\"";
    auto pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    try {
        size_t used = 0;
        int v = std::stoi(json.substr(pos), &used);
        if (used > 0) {
            out = v;
            return true;
        }
    } catch (...) {}
    return false;
}

} // namespace

DriverPackManifest parse_driver_pack_meta_json(const std::string& json) {
    DriverPackManifest m;
    if (json.find('{') == std::string::npos || json.find('}') == std::string::npos) {
        m.error = "Invalid driver meta.json payload.";
        return m;
    }
    extract_str(json, "name", m.name);
    extract_str(json, "description", m.description);
    extract_str(json, "author", m.author);
    extract_str(json, "packageVersion", m.package_version);
    extract_str(json, "driverVersion", m.driver_version);
    extract_str(json, "libraryName", m.library_name);
    extract_int(json, "minApi", m.min_api);

    if (m.name.empty() || m.library_name.empty()) {
        m.error = "Driver meta.json is missing required 'name' or 'libraryName'.";
        return m;
    }
    m.valid = true;
    return m;
}

} // namespace slate
