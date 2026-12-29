cmake_minimum_required(VERSION 3.20)

add_executable(slate-ps2 src/main.cpp)
target_link_libraries(slate-ps2 PRIVATE slate_core_common slate_core_api dl)

set_target_properties(slate-ps2 PROPERTIES
    BUILD_RPATH "$ORIGIN/../modules/armsx2:$ORIGIN/lib"
    INSTALL_RPATH "$ORIGIN/lib"
)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SLATE_SDL2 QUIET IMPORTED_TARGET sdl2)
endif()
find_path(SLATE_VULKAN_INCLUDE_DIR vulkan/vulkan.h)

if(TARGET PkgConfig::SLATE_SDL2 AND SLATE_VULKAN_INCLUDE_DIR)
    target_link_libraries(slate-ps2 PRIVATE PkgConfig::SLATE_SDL2)
    target_include_directories(slate-ps2 PRIVATE "${SLATE_VULKAN_INCLUDE_DIR}")
    target_compile_definitions(slate-ps2 PRIVATE SLATE_LINUX_GUI=1)
    message(STATUS "slate-ps2: enabling SDL2 + Vulkan desktop GUI")
else()
    message(STATUS "slate-ps2: SDL2 or Vulkan headers not found; building CLI/headless host only")
endif()
