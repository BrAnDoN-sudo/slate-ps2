cmake_minimum_required(VERSION 3.20)

add_library(slate_core_common STATIC
    src/sha256.cpp
    src/bios_validator.cpp
    src/rom_scanner.cpp
    src/config_store.cpp
    src/ds2_layout.cpp
    src/driver_pack.cpp
)

target_include_directories(slate_core_common PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(slate_core_common PUBLIC slate_core_api)
