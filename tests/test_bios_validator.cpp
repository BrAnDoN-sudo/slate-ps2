#include "slate/bios_validator.hpp"
#include "slate/sha256.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

void register_test(const char* name, void (*fn)());
void test_fail(const char* expr, const char* file, int line);

#define EXPECT_TRUE(x) do { if (!(x)) test_fail(#x, __FILE__, __LINE__); } while (0)
#define EXPECT_EQ(a, b) do { if ((a) != (b)) test_fail(#a " == " #b, __FILE__, __LINE__); } while (0)

namespace {

void write_romdir_entry(std::vector<uint8_t>& buf, size_t off, const char* name, uint32_t size) {
    std::memset(buf.data() + off, 0, 16);
    std::strncpy(reinterpret_cast<char*>(buf.data() + off), name, 10);
    buf[off + 12] = static_cast<uint8_t>(size & 0xFFu);
    buf[off + 13] = static_cast<uint8_t>((size >> 8) & 0xFFu);
    buf[off + 14] = static_cast<uint8_t>((size >> 16) & 0xFFu);
    buf[off + 15] = static_cast<uint8_t>((size >> 24) & 0xFFu);
}

std::vector<uint8_t> make_synthetic_bios(size_t total_size, const char* romver, bool include_osdsys) {
    std::vector<uint8_t> bios(total_size, 0);
    // Place ROMVER string at offset 0x10 (16) after RESET(16)
    const size_t romver_len = std::strlen(romver) + 1;
    std::memcpy(bios.data() + 0x10, romver, romver_len);

    // Put ROMDIR at offset 0x100
    const size_t dir = 0x100;
    write_romdir_entry(bios, dir + 0,  "RESET", 16);
    write_romdir_entry(bios, dir + 16, "ROMVER", static_cast<uint32_t>(romver_len));
    write_romdir_entry(bios, dir + 32, "ROMDIR", 64);
    if (include_osdsys) {
        write_romdir_entry(bios, dir + 48, "OSDSYS", 128);
    }
    return bios;
}

void test_sha256_vector() {
    const std::string abc = "abc";
    const std::string digest = slate::sha256_hex(
        reinterpret_cast<const uint8_t*>(abc.data()), abc.size()
    );
    EXPECT_EQ(digest, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

void test_valid_4mb_usa_bios() {
    auto bios = make_synthetic_bios(4u * 1024u * 1024u, "0160AC20010704", true);
    auto res = slate::validate_bios_buffer("SCPH-39001.bin", bios);
    EXPECT_EQ(res.status, slate::BiosStatus::Valid);
    EXPECT_TRUE(res.has_romdir);
    EXPECT_TRUE(res.has_reset);
    EXPECT_TRUE(res.has_osdsys);
    EXPECT_EQ(res.region, "USA");
    EXPECT_EQ(res.version, "1.60");
    EXPECT_EQ(res.build_date, "2001-07-04");
    EXPECT_EQ(res.sha256.size(), size_t{64});
}

void test_rejects_zip_archive() {
    std::vector<uint8_t> zip = {'P', 'K', 3, 4, 0, 0, 0, 0};
    auto res = slate::validate_bios_buffer("bios.zip", zip);
    EXPECT_EQ(res.status, slate::BiosStatus::Invalid);
    EXPECT_TRUE(res.message.find("archive") != std::string::npos);
}

void test_rejects_elf_and_oversized() {
    std::vector<uint8_t> elf = {0x7F, 'E', 'L', 'F', 2, 1, 1, 0};
    EXPECT_EQ(slate::validate_bios_buffer("game.elf", elf).status, slate::BiosStatus::Invalid);

    std::vector<uint8_t> iso_like(17u * 1024u * 1024u, 0);
    EXPECT_EQ(slate::validate_bios_buffer("game.iso", iso_like).status, slate::BiosStatus::Invalid);
}

struct Registrar {
    Registrar() {
        register_test("bios_sha256_known_vector", test_sha256_vector);
        register_test("bios_valid_4mb_usa_romdir", test_valid_4mb_usa_bios);
        register_test("bios_rejects_zip_archive", test_rejects_zip_archive);
        register_test("bios_rejects_elf_and_oversized", test_rejects_elf_and_oversized);
    }
} s_reg;

} // namespace
