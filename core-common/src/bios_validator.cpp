#include "slate/bios_validator.hpp"
#include "slate/sha256.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace slate {
namespace {

constexpr uint64_t kMinBiosBytes = 256ull * 1024ull;        // Allow test/trimmed images >= 256 KiB
constexpr uint64_t kStandardBiosBytes = 4ull * 1024ull * 1024ull;
constexpr uint64_t kMaxBiosBytes = 16ull * 1024ull * 1024ull;

struct RomDirEntry {
    char name[10];
    uint16_t ext_info_size;
    uint32_t size;
};
static_assert(sizeof(RomDirEntry) == 16, "ROMDIR entry must be 16 bytes");

uint32_t read_le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

std::string region_from_code(char code) {
    switch (code) {
        case 'A': return "USA";
        case 'E': return "EUR";
        case 'J': return "JPN";
        case 'H': return "ASIA";
        case 'C': return "CHN";
        case 'T': return "TEST";
        case 'X': return "DEBUG";
        default:  return "UNKNOWN";
    }
}

void parse_romver(const std::string& raw, BiosValidationResult& res) {
    // Typical ROMVER format: "0160AC20010704" (14 ASCII chars)
    if (raw.size() < 6) return;
    res.romver = raw.substr(0, std::min<size_t>(raw.size(), 14));
    if (std::isdigit(static_cast<unsigned char>(raw[0])) &&
        std::isdigit(static_cast<unsigned char>(raw[1])) &&
        std::isdigit(static_cast<unsigned char>(raw[2])) &&
        std::isdigit(static_cast<unsigned char>(raw[3]))) {
        const std::string major = raw.substr(0, 2);
        const std::string minor = raw.substr(2, 2);
        int maj_i = std::stoi(major);
        res.version = std::to_string(maj_i) + "." + minor;
    }
    res.region = region_from_code(static_cast<char>(std::toupper(static_cast<unsigned char>(raw[4]))));
    if (raw.size() >= 14) {
        bool all_digits = true;
        for (size_t i = 6; i < 14; ++i) {
            if (!std::isdigit(static_cast<unsigned char>(raw[i]))) {
                all_digits = false;
                break;
            }
        }
        if (all_digits) {
            res.build_date = raw.substr(6, 4) + "-" + raw.substr(10, 2) + "-" + raw.substr(12, 2);
        }
    }
}

bool is_zip_magic(const std::vector<uint8_t>& d) {
    return d.size() >= 4 && d[0] == 'P' && d[1] == 'K' && (d[2] == 3 || d[2] == 5 || d[2] == 7);
}

bool is_elf_magic(const std::vector<uint8_t>& d) {
    return d.size() >= 4 && d[0] == 0x7F && d[1] == 'E' && d[2] == 'L' && d[3] == 'F';
}

bool is_7z_magic(const std::vector<uint8_t>& d) {
    return d.size() >= 6 && d[0] == '7' && d[1] == 'z' && d[2] == 0xBC && d[3] == 0xAF && d[4] == 0x27 && d[5] == 0x1C;
}

bool is_rar_magic(const std::vector<uint8_t>& d) {
    return d.size() >= 4 && d[0] == 'R' && d[1] == 'a' && d[2] == 'r' && d[3] == '!';
}

// Search for PS2 ROMDIR table starting with "RESET\0\0\0\0\0" and parse entries.
size_t find_romdir_offset(const std::vector<uint8_t>& data) {
    constexpr uint8_t kResetSig[10] = {'R', 'E', 'S', 'E', 'T', 0, 0, 0, 0, 0};
    const size_t scan_limit = std::min<size_t>(data.size(), 512ull * 1024ull);
    if (scan_limit < 64) return std::string::npos;

    for (size_t off = 0; off + 64 <= scan_limit; off += 16) {
        if (std::memcmp(data.data() + off, kResetSig, sizeof(kResetSig)) == 0) {
            // Confirm next entry or nearby entry is ROMDIR
            for (size_t idx = 1; idx < 32 && off + (idx + 1) * 16 <= data.size(); ++idx) {
                const uint8_t* e = data.data() + off + idx * 16;
                if (e[0] == 0) break;
                if (std::strncmp(reinterpret_cast<const char*>(e), "ROMDIR", 6) == 0) {
                    return off;
                }
            }
        }
    }
    return std::string::npos;
}

} // namespace

BiosValidationResult validate_bios_buffer(
    const std::string& file_name,
    const std::vector<uint8_t>& data
) {
    BiosValidationResult res;
    res.file_name = file_name;
    res.file_size_bytes = data.size();
    res.region = "UNKNOWN";

    if (data.empty()) {
        res.message = "Selected file is empty.";
        return res;
    }

    if (is_zip_magic(data) || is_7z_magic(data) || is_rar_magic(data)) {
        res.message = "This looks like a compressed archive. Extract the BIOS .bin file first and select it again.";
        return res;
    }

    if (is_elf_magic(data)) {
        res.message = "This is an ELF executable, not a PS2 BIOS dump.";
        return res;
    }

    if (data.size() > kMaxBiosBytes) {
        res.message = "File is too large to be a PS2 BIOS (did you select a game ISO instead?). Standard BIOS dumps are 4 MB.";
        return res;
    }

    res.sha256 = sha256_hex(data);

    const size_t romdir_off = find_romdir_offset(data);
    if (romdir_off == std::string::npos) {
        res.message = "Could not locate a valid PS2 ROMDIR table inside this file.";
        return res;
    }

    res.has_romdir = true;
    uint64_t running_offset = 0;
    uint64_t romver_offset = 0;
    uint32_t romver_size = 0;

    for (size_t i = 0; i < 512 && romdir_off + (i + 1) * 16 <= data.size(); ++i) {
        const uint8_t* raw = data.data() + romdir_off + i * 16;
        if (raw[0] == 0) break;

        char name_buf[11]{};
        std::memcpy(name_buf, raw, 10);
        const std::string entry_name(name_buf);
        const uint32_t entry_size = read_le32(raw + 12);

        if (entry_name == "RESET") res.has_reset = true;
        if (entry_name == "OSDSYS") res.has_osdsys = true;
        if (entry_name == "ROMVER") {
            romver_offset = running_offset;
            romver_size = entry_size;
        }

        // PS2 ROMDIR module offsets are aligned up to 16 bytes.
        const uint64_t aligned = (static_cast<uint64_t>(entry_size) + 15ull) & ~15ull;
        running_offset += aligned;
    }

    if (romver_size > 0 && romver_offset + romver_size <= data.size()) {
        std::string raw_ver(reinterpret_cast<const char*>(data.data() + romver_offset),
                            std::min<uint32_t>(romver_size, 32u));
        // Trim nulls and whitespace
        while (!raw_ver.empty() && (raw_ver.back() == '\0' || raw_ver.back() == '\n' || raw_ver.back() == '\r')) {
            raw_ver.pop_back();
        }
        parse_romver(raw_ver, res);
    }

    if (!res.has_reset) {
        res.message = "ROMDIR table found, but RESET module is missing.";
        return res;
    }

    if (data.size() == kStandardBiosBytes && res.has_osdsys) {
        res.status = BiosStatus::Valid;
        res.message = "Valid 4 MB PS2 BIOS detected.";
    } else if (data.size() >= kMinBiosBytes && res.has_romdir) {
        res.status = BiosStatus::Warning;
        res.message = "PS2 ROMDIR structure detected, but file size or OSDSYS differs from a standard 4 MB retail BIOS dump.";
    } else {
        res.status = BiosStatus::Warning;
        res.message = "Partial PS2 ROMDIR header detected (non-standard size).";
    }

    return res;
}

BiosValidationResult validate_bios_file(const std::string& file_path) {
    BiosValidationResult res;
    std::filesystem::path p(file_path);
    res.file_name = p.filename().string();

    std::error_code ec;
    const uint64_t fsize = std::filesystem::file_size(p, ec);
    if (ec) {
        res.message = "Unable to read selected file.";
        return res;
    }
    res.file_size_bytes = fsize;

    if (fsize > kMaxBiosBytes) {
        res.message = "File is too large to be a PS2 BIOS (did you select a game ISO instead?). Standard BIOS dumps are 4 MB.";
        return res;
    }

    std::ifstream f(file_path, std::ios::binary);
    if (!f) {
        res.message = "Failed to open selected file.";
        return res;
    }

    std::vector<uint8_t> data(static_cast<size_t>(fsize));
    if (fsize > 0) {
        f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(fsize));
    }
    return validate_bios_buffer(res.file_name, data);
}

} // namespace slate
