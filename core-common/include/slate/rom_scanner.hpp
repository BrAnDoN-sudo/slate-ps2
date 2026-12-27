#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace slate {

struct RomEntry {
    std::string path;
    std::string file_name;
    std::string title;
    std::string extension;   // lowercase with leading dot, e.g. ".iso"
    std::string serial;      // e.g. "SLUS-20312" if detected
    uint64_t size_bytes = 0;
    bool supported = false;
};

bool is_supported_rom_extension(const std::string& ext_lower);
std::string parse_boot2_serial(const std::string& system_cnf_text);
RomEntry inspect_rom_file(const std::string& file_path);
std::vector<RomEntry> scan_rom_directory(const std::string& dir_path);

} // namespace slate
