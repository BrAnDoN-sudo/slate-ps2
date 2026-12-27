#include "slate/config_store.hpp"
#include "slate/ds2_layout.hpp"

#include <cmath>

void register_test(const char* name, void (*fn)());
void test_fail(const char* expr, const char* file, int line);

#define EXPECT_TRUE(x) do { if (!(x)) test_fail(#x, __FILE__, __LINE__); } while (0)
#define EXPECT_EQ(a, b) do { if ((a) != (b)) test_fail(#a " == " #b, __FILE__, __LINE__); } while (0)

namespace {

void test_config_roundtrip() {
    slate::SlateConfig cfg;
    cfg.preferred_core = "armsx2";
    cfg.renderer = "vulkan";
    cfg.custom_vulkan_driver = "MaliSX2-v1.0.zip";
    cfg.resolution_scale = 2.0f;
    cfg.widescreen_patch = true;
    cfg.active_layout_profile = "Action";
    cfg.per_game_cores["SLUS-20312"] = "armsx2";

    const std::string json = slate::serialize_config_json(cfg);
    slate::SlateConfig loaded;
    EXPECT_TRUE(slate::deserialize_config_json(json, loaded));
    EXPECT_EQ(loaded.preferred_core, "armsx2");
    EXPECT_EQ(loaded.custom_vulkan_driver, "MaliSX2-v1.0.zip");
    EXPECT_TRUE(std::fabs(loaded.resolution_scale - 2.0f) < 0.01f);
    EXPECT_TRUE(loaded.widescreen_patch);
    EXPECT_EQ(loaded.active_layout_profile, "Action");
    EXPECT_EQ(loaded.per_game_cores["SLUS-20312"], "armsx2");
}

void test_ds2_layout_roundtrip() {
    auto layout = slate::default_ds2_layout();
    layout.name = "JRPG";
    layout.stick_deadzone = 0.18f;
    layout.snap_to_grid = true;
    layout.controls[0].x = 0.16f;
    layout.controls[0].opacity = 0.80f;

    const std::string json = slate::serialize_layout_json(layout);
    slate::Ds2LayoutProfile parsed;
    EXPECT_TRUE(slate::deserialize_layout_json(json, parsed));
    EXPECT_EQ(parsed.name, "JRPG");
    EXPECT_TRUE(parsed.snap_to_grid);
    EXPECT_EQ(parsed.controls.size(), layout.controls.size());
    EXPECT_TRUE(std::fabs(parsed.controls[0].x - 0.16f) < 0.005f);
    EXPECT_TRUE(std::fabs(parsed.controls[0].opacity - 0.80f) < 0.005f);
}

struct Registrar {
    Registrar() {
        register_test("config_json_roundtrip", test_config_roundtrip);
        register_test("ds2_layout_json_roundtrip", test_ds2_layout_roundtrip);
    }
} s_reg;

} // namespace
