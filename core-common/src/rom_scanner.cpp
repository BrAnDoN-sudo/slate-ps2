#include "slate/rom_scanner.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>

namespace slate {
namespace {

constexpr uint64_t kIsoSectorSize = 2048;

uint32_t read_le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string to_upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return s;
}

std::string extract_iso_system_cnf(const std::string& iso_path) {
    std::ifstream f(iso_path, std::ios::binary);
    if (!f) return {};

    // Primary Volume Descriptor is at sector 16
    std::array<uint8_t, kIsoSectorSize> pvd{};
    f.seekg(static_cast<std::streamoff>(16 * kIsoSectorSize), std::ios::beg);
    f.read(reinterpret_cast<char*>(pvd.data()), static_cast<std::streamsize>(pvd.size()));
    if (f.gcount() != static_cast<std::streamsize>(pvd.size())) return {};

    if (pvd[0] != 1 || std::memcmp(pvd.data() + 1, "CD001", 5) != 0) {
        return {};
    }

    // Root directory record starts at offset 156 of PVD
    const uint32_t root_lba = read_le32(pvd.data() + 156 + 2);
    const uint32_t root_size = read_le32(pvd.data() + 156 + 10);
    if (root_size == 0 || root_size > 256u * 1024u) return {};

    std::vector<uint8_t> root_dir(root_size);
    f.seekg(static_cast<std::streamoff>(static_cast<uint64_t>(root_lba) * kIsoSectorSize), std::ios::beg);
    f.read(reinterpret_cast<char*>(root_dir.data()), static_cast<std::streamsize>(root_size));
    if (f.gcount() != static_cast<std::streamsize>(root_size)) return {};

    size_t pos = 0;
    while (pos < root_dir.size()) {
        const uint8_t rec_len = root_dir[pos];
        if (rec_len == 0) {
            // Advance to next sector boundary
            pos = ((pos / kIsoSectorSize) + 1) * kIsoSectorSize;
            continue;
        }
        if (pos + rec_len > root_dir.size() || rec_len < 34) break;

        const uint8_t name_len = root_dir[pos + 32];
        if (pos + 33 + name_len <= root_dir.size()) {
            std::string name(reinterpret_cast<const char*>(root_dir.data() + pos + 33), name_len);
            const std::string upper_name = to_upper(name);
            if (upper_name == "SYSTEM.CNF;1" || upper_name == "SYSTEM.CNF") {
                const uint32_t cnf_lba = read_le32(root_dir.data() + pos + 2);
                const uint32_t cnf_size = read_le32(root_dir.data() + pos + 10);
                if (cnf_size > 0 && cnf_size <= 16384) {
                    std::string text(cnf_size, '\0');
                    f.seekg(static_cast<std::streamoff>(static_cast<uint64_t>(cnf_lba) * kIsoSectorSize), std::ios::beg);
                    f.read(text.data(), static_cast<std::streamsize>(cnf_size));
                    return text;
                }
            }
        }
        pos += rec_len;
    }
    return {};
}

std::string clean_title_from_stem(std::string stem) {
    // Strip common region tags like "(USA)" only? Keep readable, replace underscores with spaces
    std::replace(stem.begin(), stem.end(), '_', ' ');
    return stem;
}

} // namespace

bool is_supported_rom_extension(const std::string& ext_lower) {
    static const std::array<const char*, 6> kSupported = {
        ".iso", ".chd", ".cso", ".bin", ".cue", ".elf"
    };
    const std::string e = to_lower(ext_lower);
    for (const char* s : kSupported) {
        if (e == s) return true;
    }
    return false;
}

std::string parse_boot2_serial(const std::string& system_cnf_text) {
    // Matches e.g. BOOT2 = cdrom0:\SLUS_203.12;1 -> SLUS-20312
    static const std::regex kBootRegex(
        R"(([A-Za-z]{4})_(\d{3})\.(\d{2}))"
    );
    std::smatch m;
    if (std::regex_search(system_cnf_text, m, kBootRegex)) {
        return to_upper(m[1].str()) + "-" + m[2].str() + m[3].str();
    }
    return {};
}

RomEntry inspect_rom_file(const std::string& file_path) {
    namespace fs = std::filesystem;
    RomEntry entry;
    fs::path p(file_path);
    entry.path = file_path;
    entry.file_name = p.filename().string();
    entry.extension = to_lower(p.extension().string());
    entry.title = clean_title_from_stem(p.stem().string());
    entry.supported = is_supported_rom_extension(entry.extension);

    std::error_code ec;
    entry.size_bytes = fs::file_size(p, ec);
    if (ec) entry.size_bytes = 0;

    if (entry.extension == ".iso" && entry.size_bytes > 17ull * kIsoSectorSize) {
        const std::string cnf = extract_iso_system_cnf(file_path);
        if (!cnf.empty()) {
            entry.serial = parse_boot2_serial(cnf);
        }
    }
    return entry;
}

std::vector<RomEntry> scan_rom_directory(const std::string& dir_path) {
    namespace fs = std::filesystem;
    std::vector<RomEntry> out;
    std::error_code ec;
    if (!fs::exists(dir_path, ec) || !fs::is_directory(dir_path, ec)) {
        return out;
    }

    for (const auto& item : fs::directory_iterator(dir_path, ec)) {
        if (ec) break;
        if (!item.is_regular_file(ec)) continue;
        const std::string ext = to_lower(item.path().extension().string());
        if (!is_supported_rom_extension(ext)) continue;
        out.push_back(inspect_rom_file(item.path().string()));
    }

    std::sort(out.begin(), out.end(), [](const RomEntry& a, const RomEntry& b) {
        return to_lower(a.title) < to_lower(b.title);
    });
    return out;
}

} // namespace slate
