#include "slate/rom_scanner.hpp"

void register_test(const char* name, void (*fn)());
void test_fail(const char* expr, const char* file, int line);

#define EXPECT_TRUE(x) do { if (!(x)) test_fail(#x, __FILE__, __LINE__); } while (0)
#define EXPECT_EQ(a, b) do { if ((a) != (b)) test_fail(#a " == " #b, __FILE__, __LINE__); } while (0)

namespace {

void test_extensions() {
    EXPECT_TRUE(slate::is_supported_rom_extension(".iso"));
    EXPECT_TRUE(slate::is_supported_rom_extension(".CHD"));
    EXPECT_TRUE(slate::is_supported_rom_extension(".cso"));
    EXPECT_TRUE(slate::is_supported_rom_extension(".bin"));
    EXPECT_TRUE(slate::is_supported_rom_extension(".cue"));
    EXPECT_TRUE(slate::is_supported_rom_extension(".elf"));
    EXPECT_TRUE(!slate::is_supported_rom_extension(".zip"));
    EXPECT_TRUE(!slate::is_supported_rom_extension(".txt"));
}

void test_boot2_serial_parser() {
    const std::string cnf =
        "BOOT2 = cdrom0:\\SLUS_203.12;1\r\n"
        "VER = 1.00\r\n"
        "VMODE = NTSC\r\n";
    EXPECT_EQ(slate::parse_boot2_serial(cnf), "SLUS-20312");
    EXPECT_EQ(slate::parse_boot2_serial("BOOT2 = cdrom0:\\SCES_512.34;1"), "SCES-51234");
    EXPECT_EQ(slate::parse_boot2_serial("INVALID"), "");
}

struct Registrar {
    Registrar() {
        register_test("rom_supported_extensions", test_extensions);
        register_test("rom_parse_boot2_serial", test_boot2_serial_parser);
    }
} s_reg;

} // namespace
