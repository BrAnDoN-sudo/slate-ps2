cmake_minimum_required(VERSION 3.20)

add_executable(slate_tests
    test_main.cpp
    test_bios_validator.cpp
    test_rom_scanner.cpp
    test_config_and_layout.cpp
    test_stub_core.cpp
    test_armsx2_adapter.cpp
)

target_link_libraries(slate_tests PRIVATE slate_core_common slate_core_api)
if(UNIX AND NOT APPLE)
    target_link_libraries(slate_tests PRIVATE dl)
endif()

if(TARGET core_stub)
    add_dependencies(slate_tests core_stub)
    target_compile_definitions(slate_tests PRIVATE
        SLATE_STUB_CORE_PATH="$<TARGET_FILE:core_stub>"
    )
endif()

if(TARGET core_armsx2)
    add_library(mock_libretro SHARED mock_libretro.cpp)
    target_link_libraries(mock_libretro PRIVATE slate_core_api)
    set_target_properties(mock_libretro PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    add_dependencies(slate_tests core_armsx2 mock_libretro)
    target_compile_definitions(slate_tests PRIVATE
        SLATE_ARMSX2_ADAPTER_PATH="$<TARGET_FILE:core_armsx2>"
        SLATE_MOCK_LIBRETRO_PATH="$<TARGET_FILE:mock_libretro>"
    )
endif()

add_test(NAME slate_unit_tests COMMAND slate_tests)
