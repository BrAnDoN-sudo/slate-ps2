cmake_minimum_required(VERSION 3.20)

add_executable(slate_tests
    test_main.cpp
    test_bios_validator.cpp
    test_rom_scanner.cpp
    test_config_and_layout.cpp
    test_stub_core.cpp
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

add_test(NAME slate_unit_tests COMMAND slate_tests)
