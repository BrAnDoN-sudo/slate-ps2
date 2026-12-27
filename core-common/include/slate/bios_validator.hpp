#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace slate {

enum class BiosStatus {
    Valid,
    Warning,
    Invalid
};

struct BiosValidationResult {
    BiosStatus status = BiosStatus::Invalid;
    std::string file_name;
    uint64_t file_size_bytes = 0;
    std::string sha256;
    std::string romver;       // Raw 14-char ROMVER string if found
    std::string version;      // Formatted e.g. "1.60"
    std::string region;       // "USA", "EUR", "JPN", "ASIA", "UNKNOWN"
    std::string build_date;   // "YYYY-MM-DD" if parsed
    bool has_romdir = false;
    bool has_reset = false;
    bool has_osdsys = false;
    std::string message;
};

BiosValidationResult validate_bios_buffer(
    const std::string& file_name,
    const std::vector<uint8_t>& data
);

BiosValidationResult validate_bios_file(const std::string& file_path);

} // namespace slate
