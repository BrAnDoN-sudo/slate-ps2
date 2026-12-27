#pragma once

#include <cstdint>
#include <string>

namespace slate {

struct DriverPackManifest {
    bool valid = false;
    std::string name;
    std::string description;
    std::string author;
    std::string package_version;
    std::string driver_version;
    std::string library_name;
    int min_api = 0;
    std::string error;
};

/*
 * Parses AdrenoTools / MaliSX2 compatible `meta.json` inside custom Vulkan
 * driver `.zip` packs (never shipped in the base APK).
 */
DriverPackManifest parse_driver_pack_meta_json(const std::string& json);

} // namespace slate
